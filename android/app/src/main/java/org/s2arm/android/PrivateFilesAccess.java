// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
package org.s2arm.android;

import java.io.File;
import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.LinkOption;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Collections;
import java.util.HashSet;
import java.util.List;
import java.util.Locale;
import java.util.Set;

/**
 * Path logic behind PrivateFilesProvider: one documents root over Context.getFilesDir().
 *
 * <p>Document ids are "root" for files/ itself and "root/&lt;path&gt;" below it. Only an allowlist of
 * top-level directories is exposed (fail closed: a directory added to files/ later stays private until
 * it is listed here). Everything else in files/ is never listed and never resolvable:
 * <ul>
 *   <li>keys/ (the player's prod.keys, PlayerKeys) and pack-out/ (on-device packing copies prod.keys and
 *       title.keys into pack-out/run-&lt;time&gt;/keys/ for the length of a pack);
 *   <li>code the app loads into its own process: rootfs/ and tool/ (packing toolchain), gpu_drivers/
 *       (custom Vulkan driver, dlopen), dev-runtime/ (debug runtime override);
 *   <li>staging the importers write while they run (import/, import-s2arm/), home/, tmp/, caches.
 * </ul>
 * A grant handed out through the system picker (ACTION_OPEN_DOCUMENT_TREE on this root) must not let
 * another app plant code that later runs as S2Arm and reads keys/: so the exposed game, save and log
 * trees are read-only (the app has its own import / export / delete flows for them, which validate
 * what they accept), and only touch-layouts/ is writable (plain JSON, load() rejects anything invalid
 * and the game keeps the built-in layout). Names that look like key material (a "keys" directory or a
 * "*.keys" file, any case) are hidden at every depth as a second line.
 *
 * <p>A symlink never widens access: the real path of anything resolved must stay inside the same
 * exposed top-level directory, and nothing on a write path may be a symlink. The provider re-checks
 * the opened descriptor against the inode resolved here, so a swap between check and open is refused.
 *
 * <p>Pure java.io / java.nio, so the host JVM test (tests/PrivateFilesAccessTest.java) runs the
 * same resolution code the device provider runs.
 */
final class PrivateFilesAccess {
    static final String ROOT_ID = "root";

    /** Exposed top-level directories the system file manager may browse and copy out of, but not change. */
    static final Set<String> READ_ONLY_TOP_LEVEL =
        Collections.unmodifiableSet(new HashSet<>(Arrays.asList("games", "user", "logs")));
    /** Exposed top-level directories whose contents the player may also add, rename, overwrite and delete. */
    static final Set<String> WRITABLE_TOP_LEVEL = Collections.singleton("touch-layouts");

    private PrivateFilesAccess() {}

    /** Canonical root, or null when the directory cannot be resolved. */
    static Path root(File filesDir) {
        try {
            return filesDir.toPath().toRealPath();
        } catch (IOException e) {
            return null;
        }
    }

    /** True for a name that may hold key material at any depth: a "keys" directory or a "*.keys" file. */
    static boolean keyMaterial(String name) {
        String lower = name.toLowerCase(Locale.ROOT);
        return lower.equals("keys") || lower.endsWith(".keys");
    }

    private static boolean exposed(String topLevel) {
        return READ_ONLY_TOP_LEVEL.contains(topLevel) || WRITABLE_TOP_LEVEL.contains(topLevel);
    }

    /** Segments of a well-formed id below the root ("root" itself gives an empty array), or null. */
    private static String[] segments(String documentId) {
        if (documentId == null) return null;
        if (documentId.equals(ROOT_ID)) return new String[0];
        if (!documentId.startsWith(ROOT_ID + "/")) return null;
        String[] segments = documentId.substring(ROOT_ID.length() + 1).split("/", -1);
        for (String segment : segments) {
            if (segment.isEmpty() || segment.equals(".") || segment.equals("..") || segment.indexOf('\0') >= 0
                    || keyMaterial(segment))
                return null;
        }
        return exposed(segments[0]) ? segments : null;
    }

    /**
     * The existing file behind a document id, or null when the id is malformed, not exposed, or its real
     * path leaves the exposed top-level directory it names (or passes through key material).
     */
    static Path resolve(File filesDir, String documentId) {
        Path root = root(filesDir);
        String[] segments = segments(documentId);
        if (root == null || segments == null) return null;
        if (segments.length == 0) return root;
        Path candidate = root;
        for (String segment : segments) candidate = candidate.resolve(segment);
        return realInside(root, segments[0], candidate) != null ? candidate : null;
    }

    /** Real path of an existing candidate when it stays inside root/topLevel and avoids key material, else null. */
    private static Path realInside(Path root, String topLevel, Path candidate) {
        if (!Files.exists(candidate, LinkOption.NOFOLLOW_LINKS)) return null;
        Path real;
        try {
            real = candidate.toRealPath();
        } catch (IOException e) {
            return null;
        }
        if (!real.startsWith(root.resolve(topLevel))) return null;
        for (Path name : root.relativize(real)) if (keyMaterial(name.toString())) return null;
        return real;
    }

    /** True when the player may add entries inside this directory: an existing directory in a writable tree. */
    static boolean canCreateIn(File filesDir, String documentId) {
        String[] segments = segments(documentId);
        Path path = resolve(filesDir, documentId);
        return segments != null && segments.length >= 1 && WRITABLE_TOP_LEVEL.contains(segments[0])
            && path != null && symlinkFree(path) && Files.isDirectory(path, LinkOption.NOFOLLOW_LINKS);
    }

    /**
     * True when the document itself may be overwritten, renamed or deleted: it lies below a writable
     * top-level directory (the directory itself stays) and no component of its path is a symlink.
     */
    static boolean canModify(File filesDir, String documentId) {
        String[] segments = segments(documentId);
        Path path = resolve(filesDir, documentId);
        return segments != null && segments.length >= 2 && WRITABLE_TOP_LEVEL.contains(segments[0])
            && path != null && symlinkFree(path);
    }

    /** No component from the root down to path (inclusive) is a symlink: real path equals the lexical one. */
    private static boolean symlinkFree(Path path) {
        try {
            return !Files.isSymbolicLink(path) && path.toRealPath().equals(path);
        } catch (IOException e) {
            return false;
        }
    }

    /**
     * The real path a document may be opened at, or null: an existing regular file that resolves, and
     * for a write mode one the player may modify. The provider opens this path and then requires the
     * descriptor to be the same inode it saw here, so a swap after this check is refused.
     */
    static Path openTarget(File filesDir, String documentId, boolean write) {
        Path path = resolve(filesDir, documentId);
        if (path == null || (write && !canModify(filesDir, documentId))) return null;
        try {
            Path real = path.toRealPath();
            return Files.isRegularFile(real, LinkOption.NOFOLLOW_LINKS) ? real : null;
        } catch (IOException e) {
            return null;
        }
    }

    /** Document id for a path inside files/, or null when it is not below the root. */
    static String documentId(File filesDir, Path path) {
        Path root = root(filesDir);
        if (root == null || path == null || !path.startsWith(root)) return null;
        String relative = root.relativize(path).toString().replace(File.separatorChar, '/');
        return relative.isEmpty() ? ROOT_ID : ROOT_ID + "/" + relative;
    }

    /** Children of a directory sorted by name; only entries whose own id resolves are listed. */
    static List<File> children(File filesDir, Path directory) {
        File[] listed = directory.toFile().listFiles();
        if (listed == null) return Collections.emptyList();
        List<File> children = new ArrayList<>();
        for (File child : listed)
            if (resolve(filesDir, documentId(filesDir, child.toPath())) != null) children.add(child);
        children.sort((a, b) -> a.getName().compareTo(b.getName()));
        return children;
    }

    /** MIME type for a file; directories are reported by the provider as MIME_TYPE_DIR. */
    static String mimeType(String name) {
        String lower = name.toLowerCase(Locale.ROOT);
        int dot = lower.lastIndexOf('.');
        switch (dot >= 0 ? lower.substring(dot + 1) : "") {
            case "txt": case "log": case "md": return "text/plain";
            case "json": return "application/json";
            case "xml": return "text/xml";
            case "zip": case "s2arm": return "application/zip";
            case "apk": return "application/vnd.android.package-archive";
            default: return "application/octet-stream";
        }
    }

    /** New file or directory under the parent, or null when it cannot be created there. */
    static File create(File filesDir, String parentDocumentId, boolean directory, String displayName) {
        if (!canCreateIn(filesDir, parentDocumentId)) return null;
        Path parent = resolve(filesDir, parentDocumentId);
        String name = sanitize(displayName);
        if (parent == null || name == null) return null;
        File target = uniqueTarget(parent.toFile(), name);
        if (target == null) return null;
        try {
            return (directory ? target.mkdir() : target.createNewFile()) ? target : null;
        } catch (IOException e) {
            return null;
        }
    }

    /** Deletes the document and everything below it; false when it may not be modified or the delete fails. */
    static boolean delete(File filesDir, String documentId) {
        if (!canModify(filesDir, documentId)) return false;
        Path path = resolve(filesDir, documentId);
        return path != null && deleteTree(path.toFile());
    }

    /** Recursive delete; symbolic links are removed themselves, never followed out of the tree. */
    static boolean deleteTree(File file) {
        if (Files.isSymbolicLink(file.toPath())) return file.delete();
        File[] children = file.listFiles();
        if (children != null) for (File child : children) if (!deleteTree(child)) return false;
        return file.delete();
    }

    /** Renames a document in place; null when it may not be modified, the name is not plain or the target exists. */
    static File rename(File filesDir, String documentId, String displayName) {
        if (!canModify(filesDir, documentId)) return null;
        Path path = resolve(filesDir, documentId);
        String name = sanitize(displayName);
        if (path == null || name == null) return null;
        File target = new File(path.toFile().getParentFile(), name);
        return !target.exists() && path.toFile().renameTo(target) ? target : null;
    }

    /** True when the child document id lies strictly below the parent document id. */
    static boolean isChild(File filesDir, String parentDocumentId, String documentId) {
        Path parent = resolve(filesDir, parentDocumentId);
        Path child = resolve(filesDir, documentId);
        return parent != null && child != null && !child.equals(parent) && child.startsWith(parent);
    }

    /** A single plain name, or null when it could move the operation elsewhere. */
    private static String sanitize(String name) {
        if (name == null || name.isEmpty() || name.equals(".") || name.equals("..")) return null;
        if (name.indexOf('/') >= 0 || name.indexOf('\0') >= 0 || keyMaterial(name)) return null;
        return name;
    }

    /** Name with a " (n)" suffix when it is taken, like the system file manager does. */
    private static File uniqueTarget(File directory, String name) {
        File target = new File(directory, name);
        if (!target.exists()) return target;
        int dot = name.lastIndexOf('.');
        String base = dot > 0 ? name.substring(0, dot) : name;
        String extension = dot > 0 ? name.substring(dot) : "";
        for (int i = 1; i < 1000; i++) {
            target = new File(directory, base + " (" + i + ")" + extension);
            if (!target.exists()) return target;
        }
        return null;
    }
}

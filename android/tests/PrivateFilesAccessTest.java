package org.s2arm.android;

import java.io.File;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.List;

/** Host coverage for PrivateFilesAccess (the same java.nio logic the device provider uses). */
public final class PrivateFilesAccessTest {
    public static void main(String[] args) throws Exception {
        Path files = Files.createTempDirectory("s2a-private-files");
        Path outside = Files.createTempDirectory("s2a-outside");
        try {
            run(files);
            boundary(files, outside);
        } finally {
            PrivateFilesAccess.deleteTree(files.toFile());
            PrivateFilesAccess.deleteTree(outside.toFile());
        }
        System.out.println("private files access: resolution, allowlist, key material, symlinks and write scope passed");
    }

    private static void run(Path files) throws Exception {
        File dir = files.toFile();
        Path root = PrivateFilesAccess.root(dir);
        assert root != null && root.equals(files.toRealPath());

        // Malformed ids never resolve: no "..", no empty or "." segments, no absolute paths.
        Files.createDirectories(files.resolve("games"));
        Files.createDirectories(files.resolve("touch-layouts"));
        assert PrivateFilesAccess.resolve(dir, "root") != null;
        assert PrivateFilesAccess.resolve(dir, "root/games") != null;
        assert PrivateFilesAccess.resolve(dir, "root/../keys") == null;
        assert PrivateFilesAccess.resolve(dir, "root/./games") == null;
        assert PrivateFilesAccess.resolve(dir, "root//games") == null;
        assert PrivateFilesAccess.resolve(dir, "/root/games") == null;
        assert PrivateFilesAccess.resolve(dir, "games") == null;
        assert PrivateFilesAccess.resolve(dir, "root/") == null;
        assert PrivateFilesAccess.resolve(dir, "root/games/..") == null;
        assert PrivateFilesAccess.resolve(dir, "root/games/%2e%2e") == null;   // no such file: ids are not URL-decoded again
        assert PrivateFilesAccess.resolve(dir, null) == null;

        // keys/ holds the player's prod.keys: hidden in the root listing and unreachable by id, any spelling.
        Files.createDirectories(files.resolve("keys"));
        Files.write(files.resolve("keys/prod.keys"), new byte[] {1});
        assert PrivateFilesAccess.resolve(dir, "root/keys") == null;
        assert PrivateFilesAccess.resolve(dir, "root/keys/prod.keys") == null;
        assert PrivateFilesAccess.resolve(dir, "root/KEYS") == null;
        assert PrivateFilesAccess.resolve(dir, "root/keys.") == null;
        List<File> top = PrivateFilesAccess.children(dir, root);
        assert top.size() == 2 && top.get(0).getName().equals("games") && top.get(1).getName().equals("touch-layouts") : top;

        // create / rename / delete round trip inside the writable tree, duplicate names kept apart.
        File created = PrivateFilesAccess.create(dir, "root/touch-layouts", false, "app.json");
        assert created != null && created.isFile();
        File duplicate = PrivateFilesAccess.create(dir, "root/touch-layouts", false, "app.json");
        assert duplicate != null && duplicate.getName().equals("app (1).json") : duplicate;
        File subdir = PrivateFilesAccess.create(dir, "root/touch-layouts", true, "mine");
        assert subdir != null && subdir.isDirectory();
        assert PrivateFilesAccess.create(dir, "root", true, "keys") == null;
        assert PrivateFilesAccess.create(dir, "root/touch-layouts", false, "a/b") == null;
        assert PrivateFilesAccess.create(dir, "root/touch-layouts", false, "prod.keys") == null;
        assert PrivateFilesAccess.create(dir, "root/touch-layouts", true, "Keys") == null;
        assert PrivateFilesAccess.create(dir, "root/missing", false, "x") == null;

        String id = PrivateFilesAccess.documentId(dir, created.toPath());
        assert "root/touch-layouts/app.json".equals(id) : id;
        assert PrivateFilesAccess.openTarget(dir, id, true) != null;
        File renamed = PrivateFilesAccess.rename(dir, id, "app2.json");
        assert renamed != null && renamed.getName().equals("app2.json");
        assert PrivateFilesAccess.rename(dir, "root/touch-layouts/app2.json", "app (1).json") == null;
        assert PrivateFilesAccess.rename(dir, "root/touch-layouts/app2.json", "title.keys") == null;
        assert PrivateFilesAccess.rename(dir, "root", "renamed") == null;
        assert PrivateFilesAccess.rename(dir, "root/touch-layouts", "keys") == null;

        assert PrivateFilesAccess.isChild(dir, "root", "root/touch-layouts/app2.json");
        assert PrivateFilesAccess.isChild(dir, "root/touch-layouts", "root/touch-layouts/app2.json");
        assert !PrivateFilesAccess.isChild(dir, "root", "root");
        assert !PrivateFilesAccess.isChild(dir, "root/games", "root/touch-layouts/app2.json");
        assert !PrivateFilesAccess.isChild(dir, "root/keys", "root/keys/prod.keys");

        // MIME types the file manager shows.
        assert "text/plain".equals(PrivateFilesAccess.mimeType("red.log"));
        assert "application/zip".equals(PrivateFilesAccess.mimeType("game.s2arm"));
        assert "application/json".equals(PrivateFilesAccess.mimeType("touch.json"));
        assert "application/octet-stream".equals(PrivateFilesAccess.mimeType("readme"));

        assert PrivateFilesAccess.delete(dir, "root/touch-layouts/app (1).json");
        assert PrivateFilesAccess.delete(dir, "root/touch-layouts/mine");
        assert !PrivateFilesAccess.delete(dir, "root/touch-layouts");   // the top-level directory itself stays
        assert !PrivateFilesAccess.delete(dir, "root");
        assert !PrivateFilesAccess.delete(dir, "root/keys/prod.keys");
        assert Files.exists(files.resolve("keys/prod.keys"));
    }

    /** Review of #2730: what the first version still exposed or let a picker grant change. */
    private static void boundary(Path files, Path outside) throws Exception {
        File dir = files.toFile();
        Files.write(outside.resolve("secret.txt"), new byte[] {2});

        // On-device packing copies prod.keys into pack-out/run-<time>/keys/ for the length of a pack.
        Files.createDirectories(files.resolve("pack-out/run-1/keys"));
        Files.write(files.resolve("pack-out/run-1/keys/prod.keys"), new byte[] {3});
        assert PrivateFilesAccess.resolve(dir, "root/pack-out") == null;
        assert PrivateFilesAccess.resolve(dir, "root/pack-out/run-1/keys/prod.keys") == null;

        // Code the app loads into its own process is not reachable, and no new top-level entry can be planted.
        Files.createDirectories(files.resolve("gpu_drivers"));
        Files.createDirectories(files.resolve("rootfs/usr/bin"));
        assert PrivateFilesAccess.resolve(dir, "root/gpu_drivers") == null;
        assert PrivateFilesAccess.resolve(dir, "root/rootfs/usr/bin") == null;
        assert PrivateFilesAccess.create(dir, "root", true, "dev-runtime") == null;
        assert PrivateFilesAccess.create(dir, "root", false, "red.log") == null;
        for (File f : PrivateFilesAccess.children(dir, PrivateFilesAccess.root(dir)))
            assert !f.getName().equals("pack-out") && !f.getName().equals("gpu_drivers") && !f.getName().equals("rootfs") : f;

        // Key material is hidden at every depth, not only top-level keys/.
        Files.createDirectories(files.resolve("games/0100000000010000"));
        Files.write(files.resolve("games/0100000000010000/title.keys"), new byte[] {4});
        assert PrivateFilesAccess.resolve(dir, "root/games/0100000000010000/title.keys") == null;
        assert PrivateFilesAccess.children(dir, files.resolve("games/0100000000010000")).isEmpty();

        // Game, save and log trees are read-only: browse and copy out, never plant or change.
        Files.write(files.resolve("games/0100000000010000/main.so"), new byte[] {5});
        assert PrivateFilesAccess.resolve(dir, "root/games/0100000000010000/main.so") != null;
        assert PrivateFilesAccess.openTarget(dir, "root/games/0100000000010000/main.so", false) != null;
        assert PrivateFilesAccess.openTarget(dir, "root/games/0100000000010000/main.so", true) == null;
        assert !PrivateFilesAccess.canModify(dir, "root/games/0100000000010000/main.so");
        assert !PrivateFilesAccess.canCreateIn(dir, "root/games/0100000000010000");
        assert PrivateFilesAccess.create(dir, "root/games/0100000000010000", false, "evil.so") == null;
        assert PrivateFilesAccess.rename(dir, "root/games/0100000000010000/main.so", "x.so") == null;
        assert !PrivateFilesAccess.delete(dir, "root/games/0100000000010000/main.so");
        assert !PrivateFilesAccess.delete(dir, "root/games");
        assert Files.exists(files.resolve("games/0100000000010000/main.so"));
        assert !PrivateFilesAccess.canCreateIn(dir, "root");
        assert PrivateFilesAccess.canCreateIn(dir, "root/touch-layouts");

        // A symlink never leaves its exposed top-level directory: not outside files/, not into keys/ or another tree.
        Files.createSymbolicLink(files.resolve("games/out"), outside);
        Files.createSymbolicLink(files.resolve("games/k"), files.resolve("keys/prod.keys"));
        Files.createSymbolicLink(files.resolve("games/t"), files.resolve("touch-layouts"));
        Files.createSymbolicLink(files.resolve("games/ok"), files.resolve("games/0100000000010000/main.so"));
        assert PrivateFilesAccess.resolve(dir, "root/games/out") == null;
        assert PrivateFilesAccess.resolve(dir, "root/games/out/secret.txt") == null;
        assert PrivateFilesAccess.resolve(dir, "root/games/k") == null;
        assert PrivateFilesAccess.resolve(dir, "root/games/t") == null;
        assert PrivateFilesAccess.resolve(dir, "root/games/ok") != null;   // installed revisions link into objects/
        assert PrivateFilesAccess.openTarget(dir, "root/games/ok", false).equals(files.resolve("games/0100000000010000/main.so").toRealPath());

        // Nothing on a write path may be a symlink: a link in touch-layouts/ to a game file is not writable.
        Files.createSymbolicLink(files.resolve("touch-layouts/game.so"), files.resolve("games/0100000000010000/main.so"));
        assert PrivateFilesAccess.resolve(dir, "root/touch-layouts/game.so") == null;
        assert PrivateFilesAccess.openTarget(dir, "root/touch-layouts/game.so", true) == null;
        Files.createSymbolicLink(files.resolve("touch-layouts/self"), files.resolve("touch-layouts"));
        assert PrivateFilesAccess.openTarget(dir, "root/touch-layouts/self/app2.json", true) == null;
        assert !PrivateFilesAccess.canCreateIn(dir, "root/touch-layouts/self");
        assert PrivateFilesAccess.openTarget(dir, "root/touch-layouts/app2.json", true) != null;
    }
}

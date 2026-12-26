// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
package com.hrids.android;

import android.database.Cursor;
import android.database.MatrixCursor;
import android.os.CancellationSignal;
import android.os.ParcelFileDescriptor;
import android.provider.DocumentsContract.Document;
import android.provider.DocumentsContract.Root;
import android.provider.DocumentsProvider;
import android.system.ErrnoException;
import android.system.Os;
import android.system.StructStat;
import java.io.File;
import java.io.FileNotFoundException;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.List;

/**
 * Exposes the app's private files/ directory to the system file manager: a "Raynex" entry in the
 * documents sidebar, so players can browse, copy out, add, rename and delete their own data
 * (games, touch layouts, imports) on the phone.
 *
 * <p>Guarded by android.permission.MANAGE_DOCUMENTS (signature-only, held by the system documents
 * UI), so third-party apps reach a file only when the player picks it in a picker. What is exposed,
 * and what is writable, is decided in PrivateFilesAccess: games/, user/ and logs/ read-only,
 * touch-layouts/ writable, everything else in files/ (keys/, pack-out/, the code the app loads, the
 * importers' staging) never listed and never resolvable. Flags are per document, so the file manager
 * only offers create / rename / delete / write where PrivateFilesAccess allows them.
 */
public final class PrivateFilesProvider extends DocumentsProvider {
    private static final String[] DEFAULT_ROOT_PROJECTION = {
        Root.COLUMN_ROOT_ID, Root.COLUMN_DOCUMENT_ID, Root.COLUMN_TITLE,
        Root.COLUMN_FLAGS, Root.COLUMN_ICON,
    };
    private static final String[] DEFAULT_DOCUMENT_PROJECTION = {
        Document.COLUMN_DOCUMENT_ID, Document.COLUMN_DISPLAY_NAME, Document.COLUMN_MIME_TYPE,
        Document.COLUMN_FLAGS, Document.COLUMN_SIZE, Document.COLUMN_LAST_MODIFIED,
    };

    @Override public boolean onCreate() { return true; }

    private File filesDir() { return getContext().getFilesDir(); }

    @Override public Cursor queryRoots(String[] projection) {
        MatrixCursor cursor = new MatrixCursor(projection != null ? projection : DEFAULT_ROOT_PROJECTION);
        String[] columns = cursor.getColumnNames();
        Object[] values = new Object[columns.length];
        for (int i = 0; i < columns.length; i++) {
            String column = columns[i];
            if (Root.COLUMN_ROOT_ID.equals(column)) values[i] = PrivateFilesAccess.ROOT_ID;
            else if (Root.COLUMN_DOCUMENT_ID.equals(column)) values[i] = PrivateFilesAccess.ROOT_ID;
            else if (Root.COLUMN_TITLE.equals(column))
                values[i] = getContext().getString(R.string.private_files_root_title);
            else if (Root.COLUMN_FLAGS.equals(column))
                values[i] = Root.FLAG_LOCAL_ONLY | Root.FLAG_SUPPORTS_CREATE | Root.FLAG_SUPPORTS_IS_CHILD;
            else if (Root.COLUMN_ICON.equals(column)) values[i] = getContext().getApplicationInfo().icon;
        }
        cursor.addRow(values);
        return cursor;
    }

    @Override public Cursor queryDocument(String documentId, String[] projection) throws FileNotFoundException {
        Path path = PrivateFilesAccess.resolve(filesDir(), documentId);
        if (path == null) throw new FileNotFoundException(documentId);
        MatrixCursor cursor = new MatrixCursor(projection != null ? projection : DEFAULT_DOCUMENT_PROJECTION);
        addDocumentRow(cursor, documentId, path.toFile());
        return cursor;
    }

    @Override public Cursor queryChildDocuments(String parentDocumentId, String[] projection, String sortOrder)
            throws FileNotFoundException {
        Path directory = PrivateFilesAccess.resolve(filesDir(), parentDocumentId);
        if (directory == null || !Files.isDirectory(directory)) throw new FileNotFoundException(parentDocumentId);
        MatrixCursor cursor = new MatrixCursor(projection != null ? projection : DEFAULT_DOCUMENT_PROJECTION);
        List<File> children = PrivateFilesAccess.children(filesDir(), directory);
        for (File child : children) {
            String documentId = PrivateFilesAccess.documentId(filesDir(), child.toPath());
            if (documentId != null) addDocumentRow(cursor, documentId, child);
        }
        return cursor;
    }

    @Override public ParcelFileDescriptor openDocument(String documentId, String mode, CancellationSignal signal)
            throws FileNotFoundException {
        int parsed = ParcelFileDescriptor.parseMode(mode);
        boolean write = (parsed & (ParcelFileDescriptor.MODE_WRITE_ONLY | ParcelFileDescriptor.MODE_READ_WRITE)) != 0;
        Path real = PrivateFilesAccess.openTarget(filesDir(), documentId, write);
        if (real == null) throw new FileNotFoundException(documentId);
        // Check-then-open race: remember the inode resolved above, open without creating or truncating,
        // and keep the descriptor only if it is that same inode (a path component swapped for a symlink
        // in between opens something else and is refused before anything was written or truncated).
        StructStat before;
        try {
            before = Os.lstat(real.toString());
        } catch (ErrnoException e) {
            throw new FileNotFoundException(documentId);
        }
        boolean truncate = (parsed & ParcelFileDescriptor.MODE_TRUNCATE) != 0;
        ParcelFileDescriptor fd = ParcelFileDescriptor.open(real.toFile(),
            parsed & ~(ParcelFileDescriptor.MODE_CREATE | ParcelFileDescriptor.MODE_TRUNCATE));
        try {
            StructStat after = Os.fstat(fd.getFileDescriptor());
            if (after.st_dev != before.st_dev || after.st_ino != before.st_ino)
                throw new FileNotFoundException(documentId + " changed while opening");
            if (truncate) Os.ftruncate(fd.getFileDescriptor(), 0);
            return fd;
        } catch (ErrnoException | FileNotFoundException e) {
            try { fd.close(); } catch (java.io.IOException ignored) { }
            throw e instanceof FileNotFoundException ? (FileNotFoundException) e : new FileNotFoundException(documentId);
        }
    }

    @Override public String createDocument(String parentDocumentId, String mimeType, String displayName)
            throws FileNotFoundException {
        boolean directory = Document.MIME_TYPE_DIR.equals(mimeType);
        File created = PrivateFilesAccess.create(filesDir(), parentDocumentId, directory, displayName);
        String documentId = created != null ? PrivateFilesAccess.documentId(filesDir(), created.toPath()) : null;
        if (documentId == null) throw new FileNotFoundException(displayName + " in " + parentDocumentId);
        return documentId;
    }

    @Override public void deleteDocument(String documentId) throws FileNotFoundException {
        if (!PrivateFilesAccess.delete(filesDir(), documentId)) throw new FileNotFoundException(documentId);
    }

    @Override public String renameDocument(String documentId, String displayName) throws FileNotFoundException {
        File renamed = PrivateFilesAccess.rename(filesDir(), documentId, displayName);
        String newDocumentId = renamed != null ? PrivateFilesAccess.documentId(filesDir(), renamed.toPath()) : null;
        if (newDocumentId == null) throw new FileNotFoundException(documentId);
        return newDocumentId;
    }

    @Override public boolean isChildDocument(String parentDocumentId, String documentId) {
        return PrivateFilesAccess.isChild(filesDir(), parentDocumentId, documentId);
    }

    /** Create inside writable directories; write / rename / delete only for what the player may modify. */
    private int flags(String documentId, boolean directory) {
        int flags = 0;
        if (directory && PrivateFilesAccess.canCreateIn(filesDir(), documentId)) flags |= Document.FLAG_DIR_SUPPORTS_CREATE;
        if (PrivateFilesAccess.canModify(filesDir(), documentId)) {
            flags |= Document.FLAG_SUPPORTS_DELETE | Document.FLAG_SUPPORTS_RENAME;
            if (!directory) flags |= Document.FLAG_SUPPORTS_WRITE;
        }
        return flags;
    }

    private void addDocumentRow(MatrixCursor cursor, String documentId, File file) {
        boolean directory = file.isDirectory();
        String[] columns = cursor.getColumnNames();
        Object[] values = new Object[columns.length];
        for (int i = 0; i < columns.length; i++) {
            String column = columns[i];
            if (Document.COLUMN_DOCUMENT_ID.equals(column)) values[i] = documentId;
            else if (Document.COLUMN_DISPLAY_NAME.equals(column)) values[i] = file.getName();
            else if (Document.COLUMN_MIME_TYPE.equals(column))
                values[i] = directory ? Document.MIME_TYPE_DIR : PrivateFilesAccess.mimeType(file.getName());
            else if (Document.COLUMN_FLAGS.equals(column)) values[i] = flags(documentId, directory);
            else if (Document.COLUMN_SIZE.equals(column)) values[i] = directory ? null : file.length();
            else if (Document.COLUMN_LAST_MODIFIED.equals(column)) values[i] = file.lastModified();
        }
        cursor.addRow(values);
    }
}

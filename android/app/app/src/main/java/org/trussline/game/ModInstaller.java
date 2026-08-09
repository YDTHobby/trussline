/*
 * This source file is part of Trussline.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

package org.trussline.game;

import android.app.Activity;
import android.content.Intent;
import android.database.Cursor;
import android.net.Uri;
import android.provider.OpenableColumns;
import android.util.Log;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.file.AtomicMoveNotSupportedException;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;

/**
 * Install a mod bundle from a user-picked file (ROADMAP 8.3, D-111).
 *
 * <p>This is the <em>only</em> mod delivery path on Android. There is no in-app
 * repository browser: a project-operated one could serve only content with
 * redistribution rights (R-21), and the upstream host sits behind bot protection
 * that answers non-browser clients with a proof-of-work challenge at HTTP 200 —
 * which V-150 caught being written into {@code <mod>.zip} and reported as
 * success.
 *
 * <p>It also makes V-150's failure message true. That message tells players to
 * "place the .zip in your 'mods' folder", which on Android is app-private
 * storage that {@code adb push} cannot even reach without {@code run-as}. The
 * system document picker is how a player actually gets a file in there.
 *
 * <p>Everything here treats the picked file as hostile input, because it is: the
 * user obtained it from somewhere we know nothing about.
 */
final class ModInstaller {

    private static final String TAG = "Trussline/ModInstall";

    /** Arbitrary but distinctive; 'MOD' in hex. */
    static final int REQUEST_CODE = 0x4D4F44;

    /**
     * Refuse anything larger than this rather than filling the user's storage.
     * Generous next to the base content (tens of MB) and far under the point
     * where the copy would look like a hang.
     */
    private static final long MAX_BYTES = 1024L * 1024L * 1024L;

    private static final int COPY_BUFFER = 256 * 1024;

    /** Result of an install attempt, delivered on a background thread. */
    interface Callback {
        void onModInstallFinished(boolean ok, String installedPath, String message);
    }

    private ModInstaller() {
    }

    static void launch(Activity activity) {
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        // Providers are inconsistent about the MIME type they report for a zip:
        // Drive and some file managers hand back octet-stream. Filtering on
        // application/zip alone greys out files the user can plainly see, which
        // reads as a bug in us. Offer the union and validate the content
        // ourselves rather than trusting the declared type at all.
        intent.setType("*/*");
        intent.putExtra(Intent.EXTRA_MIME_TYPES, new String[] {
                "application/zip",
                "application/x-zip-compressed",
                "application/octet-stream",
        });
        try {
            activity.startActivityForResult(intent, REQUEST_CODE);
        } catch (android.content.ActivityNotFoundException exception) {
            Log.e(TAG, "No document picker is available on this device", exception);
        }
    }

    /**
     * Copy the picked document into {@code <filesDir>/mods}. Runs the transfer on
     * a worker thread and reports through {@code callback} from that thread.
     */
    static void handleResult(final Activity activity, int resultCode, Intent data,
            final Callback callback) {
        if (resultCode != Activity.RESULT_OK || data == null || data.getData() == null) {
            // Cancelling the picker is an ordinary outcome, not a failure worth
            // an error dialog. Report it so native can drop its pending state.
            callback.onModInstallFinished(false, null, null);
            return;
        }

        final Uri uri = data.getData();
        new Thread(new Runnable() {
            @Override
            public void run() {
                String installedPath = null;
                String message;
                try {
                    installedPath = copyToModsDirectory(activity, uri);
                    message = null;
                } catch (InstallException exception) {
                    message = exception.getMessage();
                    Log.w(TAG, "Mod install refused: " + message);
                } catch (Exception exception) {
                    message = "Could not read the selected file: " + exception;
                    Log.e(TAG, "Mod install failed", exception);
                }
                callback.onModInstallFinished(installedPath != null, installedPath, message);
            }
        }, "trussline-mod-install").start();
    }

    private static String copyToModsDirectory(Activity activity, Uri uri) throws Exception {
        final String name = safeBundleName(queryDisplayName(activity, uri));
        final File modsDirectory = new File(activity.getFilesDir(), "mods");
        if (!modsDirectory.isDirectory() && !modsDirectory.mkdirs()) {
            throw new InstallException("Could not create the mods folder.");
        }

        final File target = new File(modsDirectory, name);
        // Write to .part and rename on success, so an interrupted copy cannot
        // leave a half-file that the cache would try to parse on next launch.
        // Same shape as the download path this replaces.
        final File partial = new File(modsDirectory, name + ".part");

        long copied = 0;
        try (InputStream input = activity.getContentResolver().openInputStream(uri)) {
            if (input == null) {
                throw new InstallException("The file could not be opened.");
            }
            try (FileOutputStream output = new FileOutputStream(partial)) {
                byte[] buffer = new byte[COPY_BUFFER];
                boolean checkedMagic = false;
                int read;
                while ((read = input.read(buffer)) >= 0) {
                    if (read == 0) {
                        continue;
                    }
                    if (!checkedMagic) {
                        // Validate before writing anything. V-150's lesson: a
                        // non-archive that reaches disk and is reported as
                        // success fails much later, with an error pointing
                        // nowhere near the cause.
                        if (read < 4 || !hasZipMagic(buffer)) {
                            throw new InstallException(
                                    "That file is not a mod archive. Trussline mods are .zip "
                                    + "bundles - if you downloaded a web page or an installer "
                                    + "by mistake, pick the .zip instead.");
                        }
                        checkedMagic = true;
                    }
                    copied += read;
                    if (copied > MAX_BYTES) {
                        throw new InstallException("That file is larger than 1 GB, which is bigger "
                                + "than any expected mod. Install refused.");
                    }
                    output.write(buffer, 0, read);
                }
                if (!checkedMagic) {
                    throw new InstallException("That file is empty.");
                }
                output.getFD().sync();
            }

            if (target.exists() && !target.delete()) {
                throw new InstallException("A mod with this name is installed and could not be replaced.");
            }
            move(partial, target);
        } finally {
            if (partial.exists() && !partial.delete()) {
                Log.w(TAG, "Could not remove leftover " + partial);
            }
        }

        Log.i(TAG, "Installed " + target + " (" + copied + " bytes)");
        return target.getAbsolutePath();
    }

    private static boolean hasZipMagic(byte[] header) {
        // Local file header, plus the empty- and spanned-archive variants that
        // GUI_RepositorySelector already accepts.
        if (header[0] != 'P' || header[1] != 'K') {
            return false;
        }
        return (header[2] == 3 && header[3] == 4)
                || (header[2] == 5 && header[3] == 6)
                || (header[2] == 7 && header[3] == 8);
    }

    private static void move(File from, File to) throws IOException {
        try {
            Files.move(from.toPath(), to.toPath(),
                    StandardCopyOption.REPLACE_EXISTING, StandardCopyOption.ATOMIC_MOVE);
        } catch (AtomicMoveNotSupportedException ignored) {
            Files.move(from.toPath(), to.toPath(), StandardCopyOption.REPLACE_EXISTING);
        }
    }

    private static String queryDisplayName(Activity activity, Uri uri) {
        try (Cursor cursor = activity.getContentResolver()
                .query(uri, new String[] {OpenableColumns.DISPLAY_NAME}, null, null, null)) {
            if (cursor != null && cursor.moveToFirst()) {
                int column = cursor.getColumnIndex(OpenableColumns.DISPLAY_NAME);
                if (column >= 0 && !cursor.isNull(column)) {
                    return cursor.getString(column);
                }
            }
        } catch (Exception exception) {
            Log.w(TAG, "Could not read the document's display name", exception);
        }
        return null;
    }

    /**
     * Reduce a provider-supplied display name to something safe to use as a
     * filename.
     *
     * <p>The name arrives from a {@code ContentProvider} that may be any app on
     * the device, so it is untrusted string data - not a filename. A name like
     * {@code ../../databases/x.zip} must not escape the mods directory, and
     * separators must not create subdirectories the cache would not scan.
     * Everything outside a conservative allow-list becomes an underscore.
     */
    private static String safeBundleName(String displayName) {
        String candidate = displayName != null ? displayName : "";
        // Defeat traversal before anything else: keep only the last path
        // component, treating both separators as significant regardless of
        // platform, since the string did not come from this filesystem.
        int cut = Math.max(candidate.lastIndexOf('/'), candidate.lastIndexOf('\\'));
        if (cut >= 0) {
            candidate = candidate.substring(cut + 1);
        }

        StringBuilder cleaned = new StringBuilder(candidate.length());
        for (int i = 0; i < candidate.length(); ++i) {
            char c = candidate.charAt(i);
            boolean allowed = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')
                    || (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '_' || c == ' ';
            cleaned.append(allowed ? c : '_');
        }

        String name = cleaned.toString().trim();
        // A leading dot would hide the bundle from a file listing and, more to
        // the point, "." and ".." survive the allow-list above intact.
        while (name.startsWith(".")) {
            name = name.substring(1);
        }
        if (!name.toLowerCase(java.util.Locale.ROOT).endsWith(".zip")) {
            name = name + ".zip";
        }
        // Leave room for the ".part" suffix inside the usual 255-byte limit.
        final int maxLength = 240;
        if (name.length() > maxLength) {
            name = name.substring(0, maxLength - 4) + ".zip";
        }
        if (name.equals(".zip")) {
            name = "mod.zip";
        }
        return name;
    }

    /** A refusal we can explain to the user, as opposed to an unexpected failure. */
    private static final class InstallException extends Exception {
        InstallException(String message) {
            super(message);
        }
    }
}

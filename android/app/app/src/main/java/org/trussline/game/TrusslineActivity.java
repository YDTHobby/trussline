/*
 * This source file is part of Trussline.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

package org.trussline.game;

import android.content.res.AssetManager;
import android.graphics.Rect;
import android.os.Build;
import android.os.Bundle;
import android.util.Log;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;

import com.google.androidgamesdk.GameActivity;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.AtomicMoveNotSupportedException;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import java.util.Properties;

/** Installs versioned bundled game data before GameActivity loads native code. */
public final class TrusslineActivity extends GameActivity {
    private static final String TAG = "Trussline/Assets";
    private static final String SURFACE_TAG = "Trussline/SurfaceScale";
    private static final String ASSET_ROOT = "trussline-data";
    private static final String[] DATA_DIRECTORIES = {"resources", "content", "languages"};

    private native void nativeControllerOnStart();
    private native void nativeControllerOnStop();

    /**
     * Result of a mod install (ROADMAP 8.3). Called from a worker thread, not
     * the UI thread - the native side posts it onto the game's message queue.
     *
     * @param ok            true when a bundle landed in the mods directory
     * @param installedPath absolute path of the installed bundle, or null
     * @param message       reason to show the user, or null when the user simply
     *                      cancelled the picker
     */
    private native void nativeModInstallFinished(boolean ok, String installedPath, String message);

    private int requestedSurfaceWidth;
    private int requestedSurfaceHeight;

    /**
     * Dynamic resolution, called from native via JNI.
     *
     * On Android Vulkan the swapchain extent is dictated by the surface's
     * {@code currentExtent}, which the driver reports from the window's default
     * buffer size - so {@code ANativeWindow_setBuffersGeometry} from the NDK does
     * not move it. {@link SurfaceHolder#setFixedSize} does: it changes that
     * default size, the platform delivers a surfaceChanged, and the display
     * controller scales the smaller buffer to the panel during composition at no
     * cost to us. That is the whole reason DRS is affordable here (ROADMAP 6.4).
     *
     * @param width  requested buffer width, or 0 to return to the panel size
     * @param height requested buffer height, ignored when width is 0
     */
    @SuppressWarnings("unused")
    public void trusslineSetSurfaceSize(final int width, final int height) {
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                final View content = findViewById(android.R.id.content);
                final SurfaceView view = findSurfaceView(content);
                if (view == null) {
                    Log.w(TAG, "No SurfaceView found; dynamic resolution is inactive");
                    return;
                }
                final SurfaceHolder holder = view.getHolder();
                if (width <= 0 || height <= 0) {
                    requestedSurfaceWidth = 0;
                    requestedSurfaceHeight = 0;
                    // Restores "match the layout", i.e. native panel resolution.
                    holder.setSizeFromLayout();
                } else {
                    requestedSurfaceWidth = width;
                    requestedSurfaceHeight = height;
                    holder.setFixedSize(width, height);
                }
                view.post(() -> applySurfaceGeometry(view));
            }
        });
    }

    private void applySurfaceGeometry(SurfaceView view) {
        final SurfaceHolder holder = view.getHolder();
        final Surface surface = holder.getSurface();
        final Rect frame = holder.getSurfaceFrame();
        final int sourceWidth = requestedSurfaceWidth > 0
                ? requestedSurfaceWidth : frame.width();
        final int sourceHeight = requestedSurfaceHeight > 0
                ? requestedSurfaceHeight : frame.height();
        final int destinationWidth = view.getWidth();
        final int destinationHeight = view.getHeight();
        if (sourceWidth <= 0 || sourceHeight <= 0 ||
                destinationWidth <= 0 || destinationHeight <= 0 ||
                surface == null || !surface.isValid()) {
            return;
        }

        // Keep the correction as a persistent View property. A one-shot
        // SurfaceControl.Transaction#setGeometry looked right in the
        // transaction but MIUI's BLAST path overwrote it as soon as the newly
        // sized Vulkan buffer was latched, returning to a 1:1 top-left image.
        // SurfaceView's own transform is re-applied by the platform whenever
        // it updates the embedded surface, so it survives swapchain presents.
        // Pivot at the panel origin: the unscaled layer is top-left aligned.
        view.setPivotX(0.0f);
        view.setPivotY(0.0f);
        view.setScaleX((float) destinationWidth / (float) sourceWidth);
        view.setScaleY((float) destinationHeight / (float) sourceHeight);
        Log.i(SURFACE_TAG, "buffer=" + sourceWidth + "x" + sourceHeight
                + " view=" + destinationWidth + "x" + destinationHeight
                + " frame=" + frame.width() + "x" + frame.height()
                + " scale=" + view.getScaleX() + "x" + view.getScaleY());
    }

    private static SurfaceView findSurfaceView(View root) {
        if (root instanceof SurfaceView) {
            return (SurfaceView) root;
        }
        if (root instanceof android.view.ViewGroup) {
            final android.view.ViewGroup group = (android.view.ViewGroup) root;
            for (int i = 0; i < group.getChildCount(); ++i) {
                final SurfaceView found = findSurfaceView(group.getChildAt(i));
                if (found != null) {
                    return found;
                }
            }
        }
        return null;
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        try {
            installBundledData();
        } catch (IOException exception) {
            Log.e(TAG, "Bundled data installation failed", exception);
            throw new IllegalStateException("Could not install bundled game data", exception);
        }
        super.onCreate(savedInstanceState);
        final SurfaceView surfaceView = findSurfaceView(findViewById(android.R.id.content));
        if (surfaceView != null) {
            // GameActivity currently creates this as MATCH_PARENT implicitly.
            // Make that invariant explicit so a library update cannot turn a
            // fixed buffer size into a fixed on-screen view size.
            final ViewGroup.LayoutParams params = surfaceView.getLayoutParams();
            if (params != null) {
                params.width = ViewGroup.LayoutParams.MATCH_PARENT;
                params.height = ViewGroup.LayoutParams.MATCH_PARENT;
                surfaceView.setLayoutParams(params);
            }
            surfaceView.getHolder().addCallback(new SurfaceHolder.Callback() {
                @Override public void surfaceCreated(SurfaceHolder holder) {
                    surfaceView.post(() -> applySurfaceGeometry(surfaceView));
                }

                @Override public void surfaceChanged(SurfaceHolder holder, int format,
                        int width, int height) {
                    surfaceView.post(() -> applySurfaceGeometry(surfaceView));
                }

                @Override public void surfaceDestroyed(SurfaceHolder holder) {}
            });
        }
        // A held controller axis produces no new input events, so without this
        // flag the system inactivity dim triggers mid-drive whenever steering
        // and throttle sit still (defect reported in the V-98 human run).
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        // Let the surface extend into the camera-cutout column instead of
        // leaving a black bar there; the UI already keeps clear of it.
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
            getWindow().getAttributes().layoutInDisplayCutoutMode =
                    WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
        }
        hideSystemBars();
    }

    /**
     * Open the system document picker so the user can install a mod bundle.
     * Called from native (ROADMAP 8.3, D-111 - this is the only mod delivery
     * path on Android).
     */
    @SuppressWarnings("unused")
    public void trusslineRequestModInstall() {
        runOnUiThread(() -> ModInstaller.launch(this));
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, android.content.Intent data) {
        if (requestCode == ModInstaller.REQUEST_CODE) {
            ModInstaller.handleResult(this, resultCode, data, this::nativeModInstallFinished);
            return;
        }
        super.onActivityResult(requestCode, resultCode, data);
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        // The system restores its bars whenever focus round-trips (dialogs,
        // Home, the notification shade); re-request immersive each time.
        if (hasFocus) {
            hideSystemBars();
        }
    }

    /** Immersive-sticky fullscreen: bars hidden, a swipe shows them transiently. */
    private void hideSystemBars() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            WindowInsetsController controller = getWindow().getInsetsController();
            if (controller != null) {
                controller.setSystemBarsBehavior(
                        WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
                controller.hide(WindowInsets.Type.statusBars() | WindowInsets.Type.navigationBars());
            }
        } else {
            getWindow().getDecorView().setSystemUiVisibility(
                    View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                    | View.SYSTEM_UI_FLAG_FULLSCREEN
                    | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                    | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                    | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                    | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION);
        }
    }

    @Override
    protected void onStart() {
        super.onStart();
        nativeControllerOnStart();
    }

    @Override
    protected void onStop() {
        nativeControllerOnStop();
        super.onStop();
    }

    /** Called by android_main after the engine has completed orderly shutdown. */
    private void finishFromNative() {
        runOnUiThread(this::finishAndRemoveTask);
    }

    private void installBundledData() throws IOException {
        Properties manifest = new Properties();
        try (InputStream stream = getAssets().open(ASSET_ROOT + "/content-manifest.properties")) {
            manifest.load(stream);
        }

        String version = manifest.getProperty("version", "none");
        if ("none".equals(version)) {
            Log.i(TAG, "APK has no bundled game data; developer staging remains available");
            return;
        }

        int expectedFiles = Integer.parseInt(manifest.getProperty("fileCount"));
        long expectedBytes = Long.parseLong(manifest.getProperty("totalBytes"));
        File marker = new File(getFilesDir(), ".trussline-content-version");
        if (marker.isFile() && version.equals(readText(marker).trim())) {
            Log.i(TAG, "Bundled game data is current: " + version);
            return;
        }

        File staging = new File(getFilesDir(), ".trussline-data-staging");
        deleteTree(staging);
        if (!staging.mkdirs()) {
            throw new IOException("Could not create staging directory " + staging);
        }

        CopyStats stats = new CopyStats();
        try {
            for (String directory : DATA_DIRECTORIES) {
                String assetPath = ASSET_ROOT + "/" + directory;
                String[] children = getAssets().list(assetPath);
                if (children != null && children.length > 0) {
                    copyAssetTree(assetPath, new File(staging, directory), stats);
                }
            }
            if (stats.files != expectedFiles || stats.bytes != expectedBytes) {
                throw new IOException("Bundled data count mismatch: expected " + expectedFiles + "/" + expectedBytes
                        + ", copied " + stats.files + "/" + stats.bytes);
            }

            for (String directory : DATA_DIRECTORIES) {
                File stagedDirectory = new File(staging, directory);
                if (stagedDirectory.isDirectory()) {
                    replaceDirectory(stagedDirectory, new File(getFilesDir(), directory));
                }
            }
            writeMarker(marker, version);
            Log.i(TAG, "Installed bundled game data: " + stats.files + " files, " + stats.bytes + " bytes, " + version);
        } finally {
            deleteTree(staging);
        }
    }

    private void copyAssetTree(String assetPath, File destination, CopyStats stats) throws IOException {
        AssetManager assets = getAssets();
        String[] children = assets.list(assetPath);
        if (children != null && children.length > 0) {
            if (!destination.isDirectory() && !destination.mkdirs()) {
                throw new IOException("Could not create " + destination);
            }
            for (String child : children) {
                copyAssetTree(assetPath + "/" + child, new File(destination, child), stats);
            }
            return;
        }

        File parent = destination.getParentFile();
        if (parent == null || (!parent.isDirectory() && !parent.mkdirs())) {
            throw new IOException("Could not create parent of " + destination);
        }
        try (InputStream input = assets.open(assetPath); FileOutputStream output = new FileOutputStream(destination)) {
            byte[] buffer = new byte[1024 * 1024];
            int read;
            while ((read = input.read(buffer)) >= 0) {
                if (read > 0) {
                    output.write(buffer, 0, read);
                    stats.bytes += read;
                }
            }
            output.getFD().sync();
        }
        stats.files++;
    }

    private void replaceDirectory(File staged, File destination) throws IOException {
        File backup = new File(getFilesDir(), "." + destination.getName() + ".previous");
        deleteTree(backup);
        if (destination.exists() && !destination.renameTo(backup)) {
            throw new IOException("Could not move current data aside: " + destination);
        }
        if (!staged.renameTo(destination)) {
            if (backup.exists() && !backup.renameTo(destination)) {
                Log.e(TAG, "Could not restore " + destination + " from " + backup);
            }
            throw new IOException("Could not install staged data: " + destination);
        }
        deleteTree(backup);
    }

    private void writeMarker(File marker, String version) throws IOException {
        File temporary = new File(getFilesDir(), ".trussline-content-version.new");
        try (FileOutputStream output = new FileOutputStream(temporary)) {
            output.write((version + "\n").getBytes(StandardCharsets.US_ASCII));
            output.getFD().sync();
        }
        try {
            Files.move(temporary.toPath(), marker.toPath(), StandardCopyOption.REPLACE_EXISTING, StandardCopyOption.ATOMIC_MOVE);
        } catch (AtomicMoveNotSupportedException ignored) {
            Files.move(temporary.toPath(), marker.toPath(), StandardCopyOption.REPLACE_EXISTING);
        }
    }

    private static String readText(File file) throws IOException {
        byte[] data = new byte[(int) file.length()];
        try (FileInputStream input = new FileInputStream(file)) {
            int offset = 0;
            while (offset < data.length) {
                int read = input.read(data, offset, data.length - offset);
                if (read < 0) break;
                offset += read;
            }
        }
        return new String(data, StandardCharsets.US_ASCII);
    }

    private static void deleteTree(File file) throws IOException {
        if (!file.exists()) return;
        if (file.isDirectory()) {
            File[] children = file.listFiles();
            if (children == null) throw new IOException("Could not list " + file);
            for (File child : children) deleteTree(child);
        }
        if (!file.delete()) throw new IOException("Could not delete " + file);
    }

    private static final class CopyStats {
        int files;
        long bytes;
    }
}

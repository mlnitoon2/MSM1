package com.bigbluebubble.msm1;

import android.app.Activity;
import android.os.Bundle;
import android.view.Choreographer;
import android.view.View;
import android.widget.TextView;
import android.graphics.BitmapFactory;
import android.graphics.Color;
import android.view.Gravity;
import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.ByteArrayOutputStream;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;

public final class MSMActivity extends Activity {
    private static native void nativeStart(String assets, String saves);
    private static native void nativeResize(int width, int height);
    private static native void nativeTick(float dt);
    private static native void nativePause();
    private static native void nativeResume();
    private static native void nativeStop();
    private static native float nativeLoadingProgress();
    private static native void nativeAuthComplete(String id, String session);
    private static native void nativeRenderIsland(int[] target);
    private LocalAuthServer authServer;
    private boolean authStarted, authenticated;
    private IslandView islandView;
    private long lastDraw;
    private LoadingView loadingView;
    private android.media.MediaPlayer loadingMusic;

    private boolean started;
    private boolean foreground;
    private long lastFrame;
    private final Choreographer.FrameCallback frame = this::onFrame;

    private void onFrame(long now) {
        if (!started || !foreground)
            return;
        float dt = lastFrame == 0 ? 0 : (now - lastFrame) / 1_000_000_000f;
        lastFrame = now;
        try {
            nativeTick(dt);
            if (loadingView != null) {
                loadingView.progress = nativeLoadingProgress();
                loadingView.invalidate();
                if (loadingView.progress >= 1f && !authStarted)
                    beginAuth();
            }
            if (authenticated && islandView != null && now - lastDraw >= 50_000_000L) {
                nativeRenderIsland(islandView.pixels);
                islandView.image.setPixels(islandView.pixels, 0, 640, 0, 0, 640, 320);
                islandView.invalidate();
                lastDraw = now;
            }
            Choreographer.getInstance().postFrameCallback(frame);
        } catch (RuntimeException error) {
            fail(error);
        }
    }

    private void immersive() {
        getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_FULLSCREEN
            | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
            | View.SYSTEM_UI_FLAG_LAYOUT_STABLE | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
            | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION);
    }

    private static String hex(byte[] bytes) {
        StringBuilder result = new StringBuilder(bytes.length * 2);
        for (byte value : bytes)
            result.append(String.format(java.util.Locale.ROOT, "%02x", value & 255));
        return result.toString();
    }

    private byte[] index() throws Exception {
        try (InputStream in = getAssets().open("asset-index.txt");
             ByteArrayOutputStream out = new ByteArrayOutputStream()) {
            byte[] buffer = new byte[8192];
            for (int n; (n = in.read(buffer)) != -1;)
                out.write(buffer, 0, n);
            return out.toByteArray();
        }
    }

    private File installAssets() throws Exception {
        byte[] manifest = index();
        String version = hex(MessageDigest.getInstance("SHA-256").digest(manifest));
        File root = new File(getFilesDir(), "original-" + version);
        File ready = new File(root, ".complete");
        if (ready.isFile())
            return root;
        if (!root.isDirectory() && !root.mkdirs())
            throw new IllegalStateException("Cannot create asset directory");
        for (String line : new String(manifest, StandardCharsets.UTF_8).split("\n")) {
            if (line.isEmpty())
                continue;
            String[] fields = line.split("\t", 2);
            if (fields.length != 2 || !fields[1].startsWith("data/"))
                throw new IllegalStateException("Invalid asset index");
            File dest = new File(root, fields[1]);
            if (!dest.getCanonicalPath().startsWith(root.getCanonicalPath() + File.separator))
                throw new IllegalStateException("Invalid asset path");
            File parent = dest.getParentFile();
            if (!parent.isDirectory() && !parent.mkdirs())
                throw new IllegalStateException("Cannot create asset subdirectory");
            MessageDigest digest = MessageDigest.getInstance("SHA-256");
            try (InputStream in = getAssets().open(fields[1]);
                 FileOutputStream out = new FileOutputStream(dest)) {
                byte[] buffer = new byte[16384];
                for (int n; (n = in.read(buffer)) != -1;) {
                    out.write(buffer, 0, n);
                    digest.update(buffer, 0, n);
                }
            }
            if (!hex(digest.digest()).equals(fields[0]))
                throw new IllegalStateException("Asset integrity failure: " + fields[1]);
        }
        if (!ready.createNewFile())
            throw new IllegalStateException("Cannot finish asset installation");
        return root;
    }

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        immersive();
        try {
            System.loadLibrary("msm1");
            File root = installAssets();
            authServer = new LocalAuthServer(new File(getFilesDir(), "local-auth"));
            nativeStart(root.getAbsolutePath(), new File(getFilesDir(), "saves").getAbsolutePath());
            started = true;
            loadingView = new LoadingView(root);
            try {
                loadingMusic = new android.media.MediaPlayer();
                loadingMusic.setDataSource(
                    new File(root, "data/audio/music/loading_music.mp3").getAbsolutePath());
                loadingMusic.setLooping(true);
                loadingMusic.prepare();
            } catch (Exception error) {
                releaseMusic();
                android.util.Log.w("MSM1", "Loading music unavailable", error);
            }
            View content = loadingView;
            content.addOnLayoutChangeListener((v, left, top, right, bottom, ol, ot, or, ob) -> {
                if (started) {
                    try {
                        nativeResize(right - left, bottom - top);
                    } catch (RuntimeException error) {
                        fail(error);
                    }
                }
            });
            setContentView(content);
        } catch (Exception | LinkageError error) {
            fail(error);
        }
    }

    private void beginAuth() {
        authStarted = true;
        final LocalAuthServer server = authServer;
        final android.content.SharedPreferences prefs =
            getSharedPreferences("local-login", MODE_PRIVATE);
        String storedDevice = prefs.getString("oudid", "");
        if (storedDevice.isEmpty()) {
            storedDevice = java.util.UUID.randomUUID().toString().replace("-", "");
            if (!prefs.edit().putString("oudid", storedDevice).commit()) {
                fail(new IllegalStateException("Cannot save local installation ID"));
                return;
            }
        }
        final String device = storedDevice;
        new Thread(() -> {
            try {
                String user = prefs.getString("username", "");
                String pass = prefs.getString("password", "");
                String common = "&t=anon&g=msm&lang=en&client_version=1.0.2&oudid=" + device;
                String request = user.isEmpty() || pass.isEmpty()
                    ? "canon=1" + common
                    : "u=" + java.net.URLEncoder.encode(user, "UTF-8")
                        + "&p=" + java.net.URLEncoder.encode(pass, "UTF-8") + common;
                org.json.JSONObject reply = new org.json.JSONObject(server.request(request));
                if (!reply.optBoolean("ok"))
                    throw new IllegalStateException(
                        reply.optString("message", "Local login failed"));
                String id = reply.getString("bbbId"), session = reply.getString("sessId");
                if (!prefs.edit()
                         .putString("username", reply.getString("username"))
                         .putString("password", reply.getString("password"))
                         .commit())
                    throw new IllegalStateException("Cannot save local login");
                runOnUiThread(() -> {
                    if (!started || isFinishing() || isDestroyed())
                        return;
                    try {
                        nativeAuthComplete(id, session);
                        authenticated = true;
                        releaseMusic();
                        loadingView = null;
                        islandView = new IslandView();
                        setContentView(islandView);
                        immersive();
                    } catch (RuntimeException error) {
                        fail(error);
                    }
                });
            } catch (Exception error) {
                runOnUiThread(() -> {
                    if (started && !isDestroyed())
                        fail(error);
                });
            }
        }, "MSM1-AuthClient").start();
    }

    private final class IslandView extends View {
        final int[] pixels = new int[640 * 320];
        final android.graphics.Bitmap image = android.graphics.Bitmap.createBitmap(
            640, 320, android.graphics.Bitmap.Config.ARGB_8888);
        final android.graphics.Paint paint = new android.graphics.Paint(3);

        IslandView() {
            super(MSMActivity.this);
        }

        @Override
        protected void onDraw(android.graphics.Canvas canvas) {
            canvas.drawColor(0xff8bc8e0);
            float scale = Math.min(getWidth() / 640f, getHeight() / 320f);
            float w = 640 * scale, h = 320 * scale;
            float x = (getWidth() - w) / 2, y = (getHeight() - h) / 2;
            canvas.drawBitmap(image, null, new android.graphics.RectF(x, y, x + w, y + h), paint);
        }
    }

    private final class LoadingView extends View {
        private final android.graphics.Bitmap background, bar;
        private final android.graphics.Paint paint = new android.graphics.Paint(3);
        float progress;

        LoadingView(File root) {
            super(MSMActivity.this);
            background = BitmapFactory.decodeFile(
                new File(root, "data/gfx/menu/logging_in.png").getAbsolutePath());
            bar = BitmapFactory.decodeFile(
                new File(root, "data/gfx/menu/loading_bar_full.png").getAbsolutePath());
        }

        @Override
        protected void onDraw(android.graphics.Canvas canvas) {
            canvas.drawColor(Color.BLACK);
            float scale = getWidth() / 960f;
            float x = getWidth() / 2f, y = getHeight() / 2f;
            draw(canvas, background, x, y, scale);
            // Original load_full.xml uses offsets (13,9), width-based HUD scale,
            // and a bottom-up mask with a 25% / 75% phase split.
            if (bar != null && progress < 1f) {
                float cx = x + 13 * scale, cy = y + 9 * scale;
                float w = bar.getWidth() * scale, h = bar.getHeight() * scale;
                int saved = canvas.save();
                canvas.clipRect(cx - w / 2, cy + h / 2 - h * progress, cx + w / 2, cy + h / 2);
                draw(canvas, bar, cx, cy, scale);
                canvas.restoreToCount(saved);
            }
        }

        private void draw(android.graphics.Canvas canvas, android.graphics.Bitmap image, float x,
            float y, float scale) {
            if (image == null)
                return;
            float w = image.getWidth() * scale, h = image.getHeight() * scale;
            canvas.drawBitmap(image, null,
                new android.graphics.RectF(x - w / 2, y - h / 2, x + w / 2, y + h / 2), paint);
        }
    }

    private void releaseMusic() {
        if (loadingMusic != null) {
            loadingMusic.release();
            loadingMusic = null;
        }
    }

    private void closeAuth() {
        if (authServer != null) {
            authServer.close();
            authServer = null;
        }
    }

    private void fail(Throwable error) {
        closeAuth();
        releaseMusic();
        Choreographer.getInstance().removeFrameCallback(frame);
        if (started)
            nativeStop();
        started = false;
        android.util.Log.e("MSM1", "Startup failed", error);
        TextView text = new TextView(this);
        text.setText("MSM1 startup failed: " + error.getMessage());
        text.setGravity(Gravity.CENTER);
        setContentView(text);
    }

    @Override
    protected void onResume() {
        super.onResume();
        immersive();
        foreground = true;
        lastFrame = 0;
        if (started) {
            nativeResume();
            if (loadingMusic != null)
                loadingMusic.start();
            Choreographer.getInstance().postFrameCallback(frame);
        }
    }

    @Override
    protected void onPause() {
        foreground = false;
        if (loadingMusic != null)
            loadingMusic.pause();
        Choreographer.getInstance().removeFrameCallback(frame);
        if (started)
            nativePause();
        super.onPause();
    }

    @Override
    protected void onDestroy() {
        closeAuth();
        releaseMusic();
        Choreographer.getInstance().removeFrameCallback(frame);
        if (started)
            nativeStop();
        started = false;
        super.onDestroy();
    }

    @Override
    public void onWindowFocusChanged(boolean focused) {
        super.onWindowFocusChanged(focused);
        if (focused)
            immersive();
    }
}

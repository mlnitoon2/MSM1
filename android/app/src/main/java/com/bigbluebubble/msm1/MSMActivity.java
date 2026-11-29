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
    private static native void nativeRenderIsland();
    private static native void nativeAttachSurface(android.view.Surface surface);
    private static native void nativeDetachSurface();
    private static native String nativeCatalog();
    private static native String nativeTakeAudio();
    private static native String nativeTakeNotice();
    private static native void nativeSelectMonster(String type);
    private static native void nativeZoom(float factor);
    private static native void nativeTouch(int phase, float x, float y);
    private static native void nativeBack();
    private static native boolean nativeAmbianceOff();
    private android.media.MediaPlayer ambience;
    private File originalRoot;
    private final java.util.Set<android.media.MediaPlayer> voices = new java.util.HashSet<>();
    private LocalAuthServer authServer;
    private boolean authStarted, authenticated;
    private IslandView islandView;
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
            if (authenticated && islandView != null) {
                updateAmbience();
                String cues = nativeTakeAudio();
                if (!cues.isEmpty())
                    for (String cue : cues.split("\n"))
                        playCue(cue);
                String notice = nativeTakeNotice();
                if (!notice.isEmpty())
                    android.widget.Toast.makeText(this, notice, android.widget.Toast.LENGTH_SHORT)
                        .show();
            }
            if (authenticated && islandView != null && islandView.surfaceReady)
                nativeRenderIsland();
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
            originalRoot = root;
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
                        showIsland();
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

    private void showIsland() {
        setContentView(islandView);
    }

    @Override
    public void onBackPressed() {
        if (authenticated)
            nativeBack();
        else
            super.onBackPressed();
    }

    private void playCue(String cue) {
        boolean sfx = cue.matches("sfx:[A-Za-z0-9_-]+\\.wav");
        if (!foreground || voices.size() >= 24 || (!sfx && !cue.matches("[A-Za-z0-9_-]+")))
            return;
        android.media.MediaPlayer voice = new android.media.MediaPlayer();
        voices.add(voice);
        try {
            voice.setDataSource(new File(originalRoot,
                sfx ? "data/audio/sfx/" + cue.substring(4) : "data/audio/music/" + cue + ".ogg")
                                    .getAbsolutePath());
            voice.setOnPreparedListener(p -> {
                if (foreground && voices.contains(p))
                    p.start();
            });
            voice.setOnCompletionListener(this::releaseVoice);
            voice.setOnErrorListener((p, what, extra) -> {
                releaseVoice(p);
                return true;
            });
            voice.prepareAsync();
        } catch (Exception error) {
            releaseVoice(voice);
        }
    }

    private void releaseVoice(android.media.MediaPlayer player) {
        if (voices.remove(player))
            player.release();
    }

    private void updateAmbience() {
        if (nativeAmbianceOff()) {
            stopAmbience();
            return;
        }
        if (ambience != null)
            return;
        android.media.MediaPlayer player = new android.media.MediaPlayer();
        ambience = player;
        try {
            player.setDataSource(
                new File(originalRoot, "data/audio/sfx/world_01_ambience.mp3").getAbsolutePath());
            player.setLooping(true);
            player.setOnPreparedListener(p -> {
                if (ambience == p && foreground)
                    p.start();
            });
            player.setOnErrorListener((p, w, e) -> {
                if (ambience == p)
                    stopAmbience();
                return true;
            });
            player.prepareAsync();
        } catch (Exception e) {
            stopAmbience();
        }
    }

    private void stopAmbience() {
        if (ambience != null) {
            ambience.release();
            ambience = null;
        }
    }

    private void stopVoices() {
        stopAmbience();
        for (android.media.MediaPlayer player : new java.util.ArrayList<>(voices))
            releaseVoice(player);
    }

    private final class IslandView
        extends android.view.SurfaceView implements android.view.SurfaceHolder.Callback {
        boolean surfaceReady;

        private boolean pinch;
        private final android.view.ScaleGestureDetector scaling;

        IslandView() {
            super(MSMActivity.this);
            getHolder().addCallback(this);
            scaling = new android.view.ScaleGestureDetector(MSMActivity.this,
                new android.view.ScaleGestureDetector.SimpleOnScaleGestureListener() {
                    @Override
                    public boolean onScale(android.view.ScaleGestureDetector d) {
                        nativeZoom(d.getScaleFactor());
                        return true;
                    }
                });
        }

        @Override
        public boolean onTouchEvent(android.view.MotionEvent event) {
            scaling.onTouchEvent(event);
            if (event.getPointerCount() > 1) {
                if (!pinch) {
                    nativeTouch(3, 0, 0);
                    pinch = true;
                }
                return true;
            }
            if (pinch) {
                if (event.getActionMasked() == android.view.MotionEvent.ACTION_UP
                    || event.getActionMasked() == android.view.MotionEvent.ACTION_CANCEL)
                    pinch = false;
                return true;
            }
            float scale = Math.min(getWidth() / 640f, getHeight() / 320f);
            if (scale <= 0)
                return false;
            float x = (event.getX() - (getWidth() - 640 * scale) / 2) / scale;
            float y = (event.getY() - (getHeight() - 320 * scale) / 2) / scale;
            int phase;
            switch (event.getActionMasked()) {
                case android.view.MotionEvent.ACTION_DOWN:
                    phase = 0;
                    break;
                case android.view.MotionEvent.ACTION_MOVE:
                    phase = 1;
                    break;
                case android.view.MotionEvent.ACTION_UP:
                    phase = 2;
                    break;
                case android.view.MotionEvent.ACTION_CANCEL:
                    phase = 3;
                    break;
                default:
                    return true;
            }
            try {
                nativeTouch(phase, x, y);
            } catch (RuntimeException error) {
                fail(error);
            }
            return true;
        }

        @Override
        public void surfaceCreated(android.view.SurfaceHolder holder) {
            if (!started)
                return;
            try {
                nativeAttachSurface(holder.getSurface());
                surfaceReady = true;
            } catch (RuntimeException error) {
                fail(error);
            }
        }

        @Override
        public void surfaceChanged(
            android.view.SurfaceHolder holder, int format, int width, int height) {}

        @Override
        public void surfaceDestroyed(android.view.SurfaceHolder holder) {
            surfaceReady = false;
            nativeDetachSurface();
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
        stopVoices();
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
        stopVoices();
        if (loadingMusic != null)
            loadingMusic.pause();
        Choreographer.getInstance().removeFrameCallback(frame);
        if (started)
            nativePause();
        super.onPause();
    }

    @Override
    protected void onDestroy() {
        stopVoices();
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

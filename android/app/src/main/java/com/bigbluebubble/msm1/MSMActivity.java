package com.bigbluebubble.msm1;

import android.app.Activity;
import android.os.Bundle;
import android.view.Choreographer;
import android.view.View;
import android.widget.ImageView;
import android.widget.TextView;
import android.widget.FrameLayout;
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
            Choreographer.getInstance().postFrameCallback(frame);
        } catch (RuntimeException error) {
            fail(error);
        }
    }

    private void immersive() {
        getWindow().getDecorView().setSystemUiVisibility(
            View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION |
            View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY | View.SYSTEM_UI_FLAG_LAYOUT_STABLE |
            View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION);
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
            nativeStart(root.getAbsolutePath(), new File(getFilesDir(), "saves").getAbsolutePath());
            started = true;
            FrameLayout content = new FrameLayout(this);
            content.setBackgroundColor(Color.BLACK);
            ImageView art = new ImageView(this);
            art.setImageBitmap(BitmapFactory.decodeFile(
                new File(root, "data/gfx/menu/logging_in.png").getAbsolutePath()));
            art.setScaleType(ImageView.ScaleType.FIT_CENTER);
            content.addView(art, new FrameLayout.LayoutParams(-1, -1));
            TextView label = new TextView(this);
            label.setText("MSM 1.0.2 — native startup test");
            label.setTextColor(Color.WHITE);
            label.setBackgroundColor(0x99000000);
            label.setPadding(16, 8, 16, 8);
            FrameLayout.LayoutParams caption = new FrameLayout.LayoutParams(-2, -2,
                Gravity.BOTTOM | Gravity.CENTER_HORIZONTAL);
            content.addView(label, caption);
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

    private void fail(Throwable error) {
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
            Choreographer.getInstance().postFrameCallback(frame);
        }
    }

    @Override
    protected void onPause() {
        foreground = false;
        Choreographer.getInstance().removeFrameCallback(frame);
        if (started)
            nativePause();
        super.onPause();
    }

    @Override
    protected void onDestroy() {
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

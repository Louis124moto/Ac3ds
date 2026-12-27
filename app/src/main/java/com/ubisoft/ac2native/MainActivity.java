package com.ubisoft.ac2native;

import android.app.Activity;
import android.content.Intent;
import android.graphics.Color;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.os.Handler;
import android.os.Looper;
import android.os.Process;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.view.WindowManager;
import android.widget.FrameLayout;
import android.widget.TextView;
import java.io.File;
import java.lang.reflect.Method;

public class MainActivity extends Activity implements SurfaceHolder.Callback, GameOverlayView.Listener {
    static {
        System.loadLibrary("ac2native");
    }

    private SurfaceView surfaceView;
    private GameOverlayView overlayView;
    private TextView bannerView;
    private boolean askedStorage = false;
    private boolean engineLaunched = false;
    private long gamepadMask = 0;

    private native void nativeOnSurfaceCreated(Surface surface);
    private native void nativeOnSurfaceDestroyed();
    private native boolean nativeStartEngine();
    private native void nativeSetTouchButtons(long mask);
    private native void nativeSetTouchAxes(float lx, float ly, float rx, float ry);
    private native void nativeSetGamepadButtons(long mask);
    private native void nativeSetGamepadAxes(float lx, float ly, float rx, float ry);

    private boolean hasAllFilesAccess() {
        if (Build.VERSION.SDK_INT < 30) return true;
        try {
            Method m = Environment.class.getMethod("isExternalStorageManager");
            Object res = m.invoke(null);
            return (res instanceof Boolean) && ((Boolean) res);
        } catch (Throwable t) {
            return true;
        }
    }

    private void requestAllFilesAccessIfNeeded() {
        if (hasAllFilesAccess() || askedStorage) return;
        askedStorage = true;
        try {
            Intent i = new Intent("android.settings.MANAGE_APP_ALL_FILES_ACCESS_PERMISSION");
            i.setData(Uri.parse("package:" + getPackageName()));
            startActivity(i);
        } catch (Throwable t) {
            try {
                startActivity(new Intent("android.settings.MANAGE_ALL_FILES_ACCESS_PERMISSION"));
            } catch (Throwable ignored) {}
        }
    }

    private void hideSystemUI() {
        View decor = getWindow().getDecorView();
        decor.setSystemUiVisibility(
            View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
            | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
            | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
            | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
            | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
            | View.SYSTEM_UI_FLAG_FULLSCREEN
        );
    }

    private static final class KillSelfRunnable implements Runnable {
        @Override
        public void run() {
            Process.killProcess(Process.myPid());
        }
    }

    private static final class RelaunchRunnable implements Runnable {
        private final Activity act;
        RelaunchRunnable(Activity a) { act = a; }
        @Override
        public void run() {
            Intent intent = new Intent(act, MainActivity.class);
            intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK);
            act.startActivity(intent);
            new Handler(Looper.getMainLooper()).postDelayed(new KillSelfRunnable(), 150);
        }
    }

    public void relaunchSelf() {
        new Handler(Looper.getMainLooper()).post(new RelaunchRunnable(this));
    }

    private void tryBootEngine() {
        if (engineLaunched) return;
        if (!hasAllFilesAccess()) {
            bannerView.setVisibility(View.VISIBLE);
            bannerView.setText("Storage Permission Required: Please grant 'All files access' in Settings and return.");
            return;
        }
        File mainElf = new File("/sdcard/ac2/main.elf");
        File sdkElf = new File("/sdcard/ac2/sdk.elf");
        if (!mainElf.exists() || !sdkElf.exists()) {
            bannerView.setVisibility(View.VISIBLE);
            bannerView.setText("Missing game assets in /sdcard/ac2/\nExpected: main.elf, sdk.elf, romfs/, save/\nRun in Termux: cp -r ~/ac2 /sdcard/ac2 (or mv ~/ac2 /sdcard/ac2)");
            return;
        }
        bannerView.setVisibility(View.GONE);
        if (nativeStartEngine()) {
            engineLaunched = true;
        } else {
            bannerView.setVisibility(View.VISIBLE);
            bannerView.setText("Failed to start engine thread. Check /sdcard/Download/ac2_apk_run_latest.txt");
        }
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        hideSystemUI();

        FrameLayout root = new FrameLayout(this);
        surfaceView = new SurfaceView(this);
        surfaceView.getHolder().setFixedSize(1280, 720);
        surfaceView.getHolder().addCallback(this);
        root.addView(surfaceView);

        overlayView = new GameOverlayView(this, this);
        root.addView(overlayView);

        bannerView = new TextView(this);
        bannerView.setTextColor(Color.WHITE);
        bannerView.setBackgroundColor(0xCC111111);
        bannerView.setPadding(32, 32, 32, 32);
        bannerView.setTextSize(15f);
        bannerView.setVisibility(View.GONE);
        root.addView(bannerView);

        setContentView(root);
        requestAllFilesAccessIfNeeded();
    }

    @Override
    protected void onResume() {
        super.onResume();
        hideSystemUI();
        if (surfaceView.getHolder().getSurface().isValid()) {
            tryBootEngine();
        }
    }

    @Override
    public void surfaceCreated(SurfaceHolder holder) {
        nativeOnSurfaceCreated(holder.getSurface());
        tryBootEngine();
    }

    @Override
    public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {}

    @Override
    public void surfaceDestroyed(SurfaceHolder holder) {
        nativeOnSurfaceDestroyed();
    }

    @Override
    public void onTouchButtonsChanged(long mask) {
        nativeSetTouchButtons(mask);
    }

    @Override
    public void onTouchAxesChanged(float lx, float ly, float rx, float ry) {
        nativeSetTouchAxes(lx, ly, rx, ry);
    }

    private long mapKeyCodeToSwitchMask(int keyCode) {
        switch (keyCode) {
            case KeyEvent.KEYCODE_BUTTON_A: return 1L << 0;
            case KeyEvent.KEYCODE_BUTTON_B: return 1L << 1;
            case KeyEvent.KEYCODE_BUTTON_X: return 1L << 2;
            case KeyEvent.KEYCODE_BUTTON_Y: return 1L << 3;
            case KeyEvent.KEYCODE_BUTTON_THUMBL: return 1L << 4;
            case KeyEvent.KEYCODE_BUTTON_THUMBR: return 1L << 5;
            case KeyEvent.KEYCODE_BUTTON_L1: return 1L << 6;
            case KeyEvent.KEYCODE_BUTTON_R1: return 1L << 7;
            case KeyEvent.KEYCODE_BUTTON_L2: return 1L << 8;
            case KeyEvent.KEYCODE_BUTTON_R2: return 1L << 9;
            case KeyEvent.KEYCODE_BUTTON_START: return 1L << 10;
            case KeyEvent.KEYCODE_BUTTON_SELECT: return 1L << 11;
            case KeyEvent.KEYCODE_DPAD_LEFT: return 1L << 12;
            case KeyEvent.KEYCODE_DPAD_UP: return 1L << 13;
            case KeyEvent.KEYCODE_DPAD_RIGHT: return 1L << 14;
            case KeyEvent.KEYCODE_DPAD_DOWN: return 1L << 15;
            default: return 0L;
        }
    }

    @Override
    public boolean onKeyDown(int keyCode, KeyEvent event) {
        long bit = mapKeyCodeToSwitchMask(keyCode);
        if (bit != 0) {
            gamepadMask |= bit;
            nativeSetGamepadButtons(gamepadMask);
            return true;
        }
        return super.onKeyDown(keyCode, event);
    }

    @Override
    public boolean onKeyUp(int keyCode, KeyEvent event) {
        long bit = mapKeyCodeToSwitchMask(keyCode);
        if (bit != 0) {
            gamepadMask &= ~bit;
            nativeSetGamepadButtons(gamepadMask);
            return true;
        }
        return super.onKeyUp(keyCode, event);
    }

    private float deadzone(float v) {
        return Math.abs(v) < 0.08f ? 0f : v;
    }

    @Override
    public boolean onGenericMotionEvent(MotionEvent event) {
        if ((event.getSource() & InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK
                && event.getAction() == MotionEvent.ACTION_MOVE) {
            float lx = deadzone(event.getAxisValue(MotionEvent.AXIS_X));
            float ly = deadzone(-event.getAxisValue(MotionEvent.AXIS_Y));
            float rx = deadzone(event.getAxisValue(MotionEvent.AXIS_Z));
            float ry = deadzone(-event.getAxisValue(MotionEvent.AXIS_RZ));
            nativeSetGamepadAxes(lx, ly, rx, ry);

            float lt = Math.max(event.getAxisValue(MotionEvent.AXIS_LTRIGGER), event.getAxisValue(MotionEvent.AXIS_BRAKE));
            float rt = Math.max(event.getAxisValue(MotionEvent.AXIS_RTRIGGER), event.getAxisValue(MotionEvent.AXIS_GAS));
            float hx = event.getAxisValue(MotionEvent.AXIS_HAT_X);
            float hy = event.getAxisValue(MotionEvent.AXIS_HAT_Y);

            long mask = gamepadMask & ~((1L << 8) | (1L << 9) | (1L << 12) | (1L << 13) | (1L << 14) | (1L << 15));
            if (lt > 0.35f) mask |= (1L << 8);
            if (rt > 0.35f) mask |= (1L << 9);
            if (hx < -0.5f) mask |= (1L << 12);
            if (hx >  0.5f) mask |= (1L << 14);
            if (hy < -0.5f) mask |= (1L << 13);
            if (hy >  0.5f) mask |= (1L << 15);
            if (mask != gamepadMask) {
                gamepadMask = mask;
                nativeSetGamepadButtons(gamepadMask);
            }
            return true;
        }
        return super.onGenericMotionEvent(event);
    }
}

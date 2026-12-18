package io.github.mamesj.pokemonds;

import android.app.Presentation;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.RectF;
import android.hardware.display.DisplayManager;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;
import android.view.Display;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.view.Window;
import android.view.WindowManager;

// One DS session, two displays. The UI owns windows; the game draws the second display's pictures
// straight into its surface (android_second_screen.h), from a thread of its own, and polls an atomic
// input snapshot. The older path (a bounded latest-frame mailbox drawn here) is kept for a game that
// does not take the surface. No game or save data is stored here.
final class SecondScreen implements DisplayManager.DisplayListener {
    static final int OFF = 0, MERGED_TOUCH = 1, PHYSICAL_DS = 2, SWAPPED_DS = 3, COMPANION = 4;
    private final GameActivity host;
    private final DisplayManager displays;
    private final Handler ui = new Handler(Looper.getMainLooper());
    private final Object pixelsLock = new Object();
    private int[] pixels = new int[256 * 192];
    private volatile int sourceWidth=256,sourceHeight=192;
    private volatile int mode;
    private volatile boolean launcher; // (the launcher uses the second screen, whatever the games' mode)
    private volatile int touch;
    private volatile boolean ready, haveFrame;
    private volatile ScreenView view;
    private volatile Surface surface;
    private volatile int surfaceSerial = 1;
    private volatile int shownSerial;
    private boolean running, resumed, closed;
    private Presentation presentation;
    private int failedDisplay = -1;

    SecondScreen(GameActivity host) {
        this.host = host;
        displays = (DisplayManager) host.getSystemService(GameActivity.DISPLAY_SERVICE);
        mode = host.getSharedPreferences("settings", 0).getInt("ds_second_screen", OFF);
        if (mode < OFF || mode > COMPANION) mode = OFF;
        if (displays != null) displays.registerDisplayListener(this, ui);
    }
    int mode() { return mode; }
    long state() { return ((long) mode << 28) | (ready ? 1L << 32 : 0) | (view != null ? 1L << 33 : 0) | touch; }
    Surface surface() { return surface; }
    int surfaceSerial() { return surfaceSerial; }
    // The game has put a picture on this surface (its serial), of this size: touches are worked out for it.
    void shown(int serial, int width, int height) {
        if (serial != surfaceSerial || width < 1 || height < 1) return;
        sourceWidth = width; sourceHeight = height;
        boolean first = shownSerial != serial;
        shownSerial = serial;
        ScreenView target = view;
        ready = target != null && surface != null;
        if (first && target != null) target.postInvalidate(); // (the drawn fallback goes, the surface shows)
    }
    void setMode(int next) {
        touch=0;
        mode = Math.max(OFF, Math.min(COMPANION, next));
        ui.post(() -> {
            if (closed) return;
            host.getSharedPreferences("settings", 0).edit().putInt("ds_second_screen", mode).apply();
            failedDisplay = -1;
            sync();
        });
    }
    void running(boolean on) {
        ui.post(() -> { if (!closed) { running = on; touch = 0; sync(); } });
    }
    void launcher(boolean on) {
        ui.post(() -> { if (!closed) { launcher = on; touch = 0; sync(); } });
    }
    void resumed(boolean on) {
        resumed = on;
        if (!on) touch = 0;
        sync();
    }
    void submit(int[] frame,int width,int height) {
        ScreenView target = view;
        if (target == null || frame == null || width<1 || height<1 || width>1024 || height>768 || frame.length!=width*height) return;
        synchronized (pixelsLock) {
            if (target != view) return;
            if(pixels.length!=frame.length)pixels=new int[frame.length];
            sourceWidth=width;sourceHeight=height;
            System.arraycopy(frame, 0, pixels, 0, pixels.length);
            haveFrame = true;
        }
        target.postInvalidateOnAnimation();
    }
    void refresh() { touch = 0; sync(); }
    void close() {
        closed = true;
        if (displays != null) displays.unregisterDisplayListener(this);
        dismiss();
        ui.removeCallbacksAndMessages(null);
    }
    private int hostDisplayId() {
        return Build.VERSION.SDK_INT >= 30 && host.getDisplay() != null
            ? host.getDisplay().getDisplayId() : host.getWindowManager().getDefaultDisplay().getDisplayId();
    }
    private boolean usable(Display display) {
        return display.isValid() && display.getDisplayId() != hostDisplayId()
            && (display.getFlags() & Display.FLAG_PRIVATE) == 0;
    }
    private Display target() {
        if (displays == null) return null;
        for (Display display : displays.getDisplays(DisplayManager.DISPLAY_CATEGORY_PRESENTATION))
            if (usable(display)) return display;
        for (Display display : displays.getDisplays()) if (usable(display)) return display;
        return null;
    }
    private void dismiss() {
        ready = false;
        touch = 0;
        view = null;
        dropSurface();
        synchronized (pixelsLock) { haveFrame = false; java.util.Arrays.fill(pixels, Color.BLACK); }
        if (presentation != null) {
            presentation.dismiss();
            presentation = null;
        }
    }
    private void sync() {
        Display target = !closed && running && resumed && (mode != OFF || launcher) ? target() : null;
        if (target == null) { dismiss(); return; }
        if (presentation != null && presentation.isShowing()
            && presentation.getDisplay().getDisplayId() == target.getDisplayId()) return;
        dismiss();
        if (target.getDisplayId() == failedDisplay) return;
        try {
            Presentation next = new Presentation(host, target) {
                @Override protected void onCreate(Bundle state) {
                    super.onCreate(state);
                    ScreenView screen = new ScreenView(getContext());
                    setContentView(screen);
                    Window window = getWindow();
                    if (window != null) {
                        window.addFlags(WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE);
                        window.getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_FULLSCREEN
                            | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                            | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                            | View.SYSTEM_UI_FLAG_LAYOUT_STABLE);
                    }
                    view = screen;
                }
                @Override public boolean dispatchKeyEvent(KeyEvent event) { return host.dispatchKeyEvent(event); }
                @Override protected void onStop() {
                    ready = false;
                    touch = 0;
                    view = null;
                    dropSurface();
                    super.onStop();
                }
            };
            presentation = next;
            next.show();
            Log.i("FulldexDisplays", "DS touchscreen on " + target.getName() + " (" + target.getDisplayId() + ")");
        } catch (RuntimeException error) {
            failedDisplay = target.getDisplayId();
            dismiss();
            Log.w("FulldexDisplays", "Second display unavailable; retaining the normal layout", error);
        }
    }
    @Override public void onDisplayAdded(int id) { failedDisplay = -1; sync(); }
    @Override public void onDisplayRemoved(int id) { failedDisplay = -1; touch = 0; sync(); }
    @Override public void onDisplayChanged(int id) { failedDisplay = -1; touch = 0; sync(); }

    private void dropSurface() {
        if (surface != null) { surface = null; surfaceSerial++; }
    }

    // The second display's picture: a surface the game draws into, with the older drawn picture
    // (onDraw) as the fallback while no surface is up or a game does not use it.
    private final class ScreenView extends SurfaceView implements SurfaceHolder.Callback {
        private Bitmap bitmap = Bitmap.createBitmap(256, 192, Bitmap.Config.ARGB_8888);
        ScreenView(android.content.Context context) {
            super(context);
            getHolder().addCallback(this);
            setWillNotDraw(false);
        }
        @Override public void surfaceCreated(SurfaceHolder holder) {
            if (this != view) return;
            surface = holder.getSurface(); surfaceSerial++; ready = false;
        }
        @Override public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {
            if (this != view) return;
            surface = holder.getSurface(); surfaceSerial++; ready = false;
        }
        @Override public void surfaceDestroyed(SurfaceHolder holder) {
            if (surface != null && surface == holder.getSurface()) { ready = false; dropSurface(); }
        }
        private final Paint paint = new Paint();
        private int pointer = -1;
        @Override protected void onDraw(Canvas canvas) {
            super.onDraw(canvas);
            // (The game draws into the surface: nothing over it here, so it shows through.)
            if (surface != null && shownSerial == surfaceSerial) return;
            int width,height;
            synchronized (pixelsLock) {
                width=sourceWidth;height=sourceHeight;
                if(bitmap.getWidth()!=width||bitmap.getHeight()!=height)bitmap=Bitmap.createBitmap(width,height,Bitmap.Config.ARGB_8888);
                bitmap.setPixels(pixels,0,width,0,0,width,height);
            }
            float scale=Math.min(getWidth()/(float)width,getHeight()/(float)height);
            float left=(getWidth()-width*scale)/2f,top=(getHeight()-height*scale)/2f;
            canvas.drawColor(Color.BLACK);
            canvas.drawBitmap(bitmap, null, new RectF(left, top, left + width * scale, top + height * scale), paint);
            ready = this == view && haveFrame;
        }
        @Override public boolean onTouchEvent(MotionEvent event) {
            if (mode == SWAPPED_DS) { touch = 0; pointer = -1; return true; }
            int action = event.getActionMasked();
            if (action == MotionEvent.ACTION_DOWN) pointer = event.getPointerId(0);
            if (action == MotionEvent.ACTION_CANCEL || action == MotionEvent.ACTION_UP
                || (action == MotionEvent.ACTION_POINTER_UP && event.getPointerId(event.getActionIndex()) == pointer)) {
                touch = 0; pointer = -1; return true;
            }
            int index = event.findPointerIndex(pointer);
            touch = index < 0 ? 0 : DsScreenGeometry.touch(getWidth(), getHeight(), event.getX(index), event.getY(index),sourceWidth,sourceHeight);
            return true;
        }
        @Override protected void onDetachedFromWindow() {
            touch = 0; pointer = -1; super.onDetachedFromWindow();
        }
    }
}

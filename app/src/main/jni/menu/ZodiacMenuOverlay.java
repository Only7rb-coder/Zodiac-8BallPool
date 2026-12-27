package com.zodiac.menu;

import android.app.Activity;
import android.app.Application;
import android.graphics.Color;
import android.graphics.PixelFormat;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.View;
import android.view.WindowManager;

import java.lang.reflect.Field;
import java.lang.reflect.Method;
import java.util.Map;

/**
 * Independent Android touch window for the safe ImGui menu.
 *
 * This class is compiled into the embedded safe-menu DEX. It does not reference
 * any game package, game class, native game method, game object, or game data.
 */
public final class ZodiacMenuOverlay implements View.OnTouchListener,
        Application.ActivityLifecycleCallbacks {
    private static final String TAG = "ZodiacMenu";
    private static final int SOURCE_BUTTON = 1;
    private static final int SOURCE_PANEL = 2;
    private static final int WINDOW_FLAGS =
            WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE |
            WindowManager.LayoutParams.FLAG_NOT_TOUCH_MODAL;

    private final Object lock = new Object();
    private final Handler mainHandler = new Handler(Looper.getMainLooper());
    private Application application;
    private Activity activity;
    private Activity viewActivity;
    private WindowManager windowManager;
    private View touchView;
    private boolean syncPosted;
    private long lastWarningMs;

    private int pendingButtonX;
    private int pendingButtonY;
    private int pendingButtonSize = 112;
    private int pendingPanelX;
    private int pendingPanelY;
    private int pendingPanelWidth = 1120;
    private int pendingPanelHeight = 1000;
    private boolean pendingMenuOpen;
    private int activeX;
    private int activeY;
    private volatile boolean touchActive;
    private int lastLoggedSource = -1;

    private final Runnable syncRunnable = new Runnable() {
        @Override
        public void run() {
            synchronized (lock) {
                syncPosted = false;
            }
            syncOnUiThread();
        }
    };

    private ZodiacMenuOverlay() {
    }

    private static native boolean safeNativeTouch(
            int source, int action, float x, float y, long eventTime);

    // Safe to poll from native/render code: this reads only a volatile primitive,
    // never an Android View. It becomes true only after add/update succeeds.
    public boolean isTouchActive() {
        return touchActive;
    }

    public static ZodiacMenuOverlay create() {
        try {
            final Application application = findApplication();
            if (application == null) return null;

            final ZodiacMenuOverlay overlay = new ZodiacMenuOverlay();
            overlay.application = application;
            overlay.mainHandler.post(new Runnable() {
                @Override
                public void run() {
                    overlay.initializeOnMainThread();
                }
            });
            return overlay;
        } catch (Throwable throwable) {
            Log.w(TAG, "Unable to create safe menu overlay", throwable);
            return null;
        }
    }

    private static Application findApplication() {
        try {
            Class<?> activityThread = Class.forName("android.app.ActivityThread");
            try {
                Method currentApplication = activityThread.getDeclaredMethod("currentApplication");
                currentApplication.setAccessible(true);
                Object result = currentApplication.invoke(null);
                if (result instanceof Application) return (Application) result;
            } catch (Throwable ignored) {
                // Fall back to the current ActivityThread below.
            }

            Method currentThread = activityThread.getDeclaredMethod("currentActivityThread");
            currentThread.setAccessible(true);
            Object thread = currentThread.invoke(null);
            if (thread == null) return null;
            Method getApplication = activityThread.getDeclaredMethod("getApplication");
            getApplication.setAccessible(true);
            Object result = getApplication.invoke(thread);
            return result instanceof Application ? (Application) result : null;
        } catch (Throwable throwable) {
            Log.w(TAG, "Android application is not ready", throwable);
            return null;
        }
    }

    private void initializeOnMainThread() {
        try {
            application.registerActivityLifecycleCallbacks(this);
            Activity resumed = findResumedActivity();
            if (resumed != null) activity = resumed;
            syncOnUiThread();
        } catch (Throwable throwable) {
            warn("Unable to register Android lifecycle callbacks", throwable);
        }
    }

    private static Field findField(Class<?> type, String name) throws NoSuchFieldException {
        Class<?> current = type;
        while (current != null) {
            try {
                Field field = current.getDeclaredField(name);
                field.setAccessible(true);
                return field;
            } catch (NoSuchFieldException ignored) {
                current = current.getSuperclass();
            }
        }
        throw new NoSuchFieldException(name);
    }

    private static Activity findResumedActivity() {
        try {
            Class<?> threadClass = Class.forName("android.app.ActivityThread");
            Method currentThread = threadClass.getDeclaredMethod("currentActivityThread");
            currentThread.setAccessible(true);
            Object thread = currentThread.invoke(null);
            if (thread == null) return null;

            Field activitiesField = findField(threadClass, "mActivities");
            Object activities = activitiesField.get(thread);
            if (!(activities instanceof Map)) return null;

            Activity fallback = null;
            for (Object value : ((Map<?, ?>) activities).values()) {
                if (value == null) continue;
                Field activityField = findField(value.getClass(), "activity");
                Object valueActivity = activityField.get(value);
                if (!(valueActivity instanceof Activity)) continue;
                Activity candidate = (Activity) valueActivity;
                if (candidate.isFinishing() || candidate.isDestroyed()) continue;
                if (fallback == null) fallback = candidate;
                try {
                    Field pausedField = findField(value.getClass(), "paused");
                    if (!pausedField.getBoolean(value)) return candidate;
                } catch (Throwable ignored) {
                    return candidate;
                }
            }
            return fallback;
        } catch (Throwable ignored) {
            return null;
        }
    }

    // Called by native code on the render thread. Only primitive pending values
    // cross this boundary; no View or ImGui object is accessed off the UI thread.
    public void sync(int buttonX, int buttonY, int buttonSize,
                     int panelX, int panelY, int panelWidth, int panelHeight,
                     boolean menuOpen) {
        synchronized (lock) {
            pendingButtonX = buttonX;
            pendingButtonY = buttonY;
            pendingButtonSize = buttonSize;
            pendingPanelX = panelX;
            pendingPanelY = panelY;
            pendingPanelWidth = panelWidth;
            pendingPanelHeight = panelHeight;
            pendingMenuOpen = menuOpen;
        }

        if (Looper.myLooper() == Looper.getMainLooper()) {
            syncOnUiThread();
            return;
        }
        synchronized (lock) {
            if (syncPosted) return;
            syncPosted = true;
        }
        if (!mainHandler.post(syncRunnable)) {
            synchronized (lock) {
                syncPosted = false;
            }
        }
    }

    private void syncOnUiThread() {
        final int buttonX;
        final int buttonY;
        final int buttonSize;
        final int panelX;
        final int panelY;
        final int panelWidth;
        final int panelHeight;
        final boolean menuOpen;
        synchronized (lock) {
            buttonX = pendingButtonX;
            buttonY = pendingButtonY;
            buttonSize = pendingButtonSize;
            panelX = pendingPanelX;
            panelY = pendingPanelY;
            panelWidth = pendingPanelWidth;
            panelHeight = pendingPanelHeight;
            menuOpen = pendingMenuOpen;
        }

        Activity current = activity;
        if (current == null || current.isFinishing() || current.isDestroyed()) {
            removeTouchView();
            return;
        }

        try {
            int x = menuOpen ? panelX : buttonX;
            int y = menuOpen ? panelY : buttonY;
            int width = menuOpen ? panelWidth : buttonSize;
            int height = menuOpen ? panelHeight : buttonSize;
            int source = menuOpen ? SOURCE_PANEL : SOURCE_BUTTON;
            if (width <= 0 || height <= 0) {
                removeTouchView();
                return;
            }

            View decor = current.getWindow().getDecorView();
            if (decor.getWindowToken() == null) {
                removeTouchView();
                return;
            }

            if (touchView != null && viewActivity != current) removeTouchView();
            if (windowManager == null || viewActivity != current) {
                windowManager = (WindowManager) current.getSystemService(
                        android.content.Context.WINDOW_SERVICE);
            }
            if (windowManager == null) return;

            WindowManager.LayoutParams params = new WindowManager.LayoutParams(
                    width, height, WindowManager.LayoutParams.TYPE_APPLICATION_PANEL,
                    WINDOW_FLAGS, PixelFormat.TRANSLUCENT);
            params.gravity = Gravity.TOP | Gravity.LEFT;
            // An application panel is positioned in its parent activity's
            // coordinates. Do not add the decor's absolute screen origin here.
            params.x = x;
            params.y = y;
            params.token = decor.getWindowToken();
            params.windowAnimations = 0;
            params.setTitle("ZodiacSafeMenu");
            params.softInputMode = WindowManager.LayoutParams.SOFT_INPUT_STATE_UNCHANGED |
                    WindowManager.LayoutParams.SOFT_INPUT_ADJUST_NOTHING;
            activeX = x;
            activeY = y;

            if (touchView == null) {
                View view = new View(current);
                view.setBackgroundColor(Color.TRANSPARENT);
                view.setClickable(true);
                view.setOnTouchListener(this);
                view.setTag(Integer.valueOf(source));
                windowManager.addView(view, params);
                touchView = view;
                viewActivity = current;
                Log.i(TAG, "Touch window attached: source=" + source +
                        " x=" + x + " y=" + y + " width=" + width + " height=" + height);
                lastLoggedSource = source;
            } else {
                touchView.setTag(Integer.valueOf(source));
                windowManager.updateViewLayout(touchView, params);
                if (lastLoggedSource != source) {
                    Log.i(TAG, "Touch window source changed to " + source +
                            " x=" + x + " y=" + y + " width=" + width + " height=" + height);
                    lastLoggedSource = source;
                }
            }
            touchActive = true;
        } catch (Throwable throwable) {
            warn("Unable to synchronize safe menu touch window", throwable);
            removeTouchView();
        }
    }

    @Override
    public boolean onTouch(View view, MotionEvent event) {
        // This window exists only inside the button/panel bounds. Returning true
        // consumes that gesture. Android delivers touches outside it to the game.
        try {
            Object tag = view.getTag();
            int source = tag instanceof Integer ? ((Integer) tag).intValue() : 0;
            int action = event.getActionMasked();
            if (source == 0) return true;
            if (action == MotionEvent.ACTION_POINTER_DOWN ||
                    action == MotionEvent.ACTION_POINTER_UP) {
                return true;
            }
            // MotionEvent local coordinates remain valid even when a drag leaves
            // the small window. Adding its logical EGL origin avoids raw-screen,
            // decor-inset, and parent-window double-offset errors.
            float x = activeX + event.getX();
            float y = activeY + event.getY();
            safeNativeTouch(source, action, x, y, event.getEventTime());
        } catch (Throwable throwable) {
            warn("Safe menu touch dispatch failed", throwable);
        }
        return true;
    }

    private void warn(String message, Throwable throwable) {
        long now = System.currentTimeMillis();
        synchronized (lock) {
            if (now - lastWarningMs < 5000L) return;
            lastWarningMs = now;
        }
        Log.w(TAG, message, throwable);
    }

    private void removeTouchView() {
        touchActive = false;
        lastLoggedSource = -1;
        if (touchView != null && windowManager != null) {
            try {
                touchView.setOnTouchListener(null);
                windowManager.removeViewImmediate(touchView);
            } catch (Throwable ignored) {
                // The activity may already have destroyed its window.
            }
        }
        touchView = null;
        viewActivity = null;
    }

    @Override
    public void onActivityResumed(Activity resumed) {
        if (Looper.myLooper() != Looper.getMainLooper()) return;
        if (activity != resumed) removeTouchView();
        activity = resumed;
        syncOnUiThread();
    }

    @Override
    public void onActivityPaused(Activity paused) {
        if (activity == paused) {
            removeTouchView();
            activity = null;
            windowManager = null;
        }
    }

    @Override
    public void onActivityDestroyed(Activity destroyed) {
        if (activity == destroyed || viewActivity == destroyed) {
            removeTouchView();
            activity = null;
            windowManager = null;
        }
    }

    @Override public void onActivityCreated(Activity value, Bundle state) { }
    @Override public void onActivityStarted(Activity value) { }
    @Override public void onActivityStopped(Activity value) { }
    @Override public void onActivitySaveInstanceState(Activity value, Bundle state) { }
}

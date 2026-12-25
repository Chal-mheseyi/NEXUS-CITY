package com.nexion.online.ui;

import android.annotation.SuppressLint;
import android.app.Activity;
import android.graphics.Color;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;
import android.view.MotionEvent;
import android.view.ViewGroup;
import android.webkit.ConsoleMessage;
import android.webkit.JavascriptInterface;
import android.webkit.WebChromeClient;
import android.webkit.WebSettings;
import android.webkit.WebView;
import android.webkit.WebViewClient;
import android.widget.FrameLayout;
import org.json.JSONObject;
import java.util.Arrays;

public class CefOverlayManager {
    private static final String TAG = "NexusCEF";
    private static final int MAX_RECTS = 4;

    public interface ActionListener {
        void onCefAction(String action, String payload);
    }

    private final Activity activity;
    private final ActionListener listener;
    private final Handler mainHandler = new Handler(Looper.getMainLooper());
    private WebView webView;
    private boolean pageReady = false;
    private volatile boolean interactive = false;
    private volatile boolean rectGesture = false;
    private volatile float[] mk = new float[0];

    // Up to MAX_RECTS touch areas (id 0 = interaction prompt, id 1 = speedometer, ...)
    private final Object rectLock = new Object();
    private final float[][] rects = new float[MAX_RECTS][4];
    private final boolean[] rectOn = new boolean[MAX_RECTS];

    public CefOverlayManager(Activity activity, ActionListener listener) {
        this.activity = activity;
        this.listener = listener;
    }

    @SuppressLint("SetJavaScriptEnabled")
    public void attach() {
        mainHandler.post(() -> {
            if (webView != null) return;
            webView = new WebView(activity) {
                @Override
                public boolean dispatchTouchEvent(MotionEvent ev) {
                    if (interactive) return super.dispatchTouchEvent(ev);
                    if (ev.getActionMasked() == MotionEvent.ACTION_DOWN) {
                        rectGesture = hitMk(ev.getX(), ev.getY()) || hitRect(ev.getX(), ev.getY());
                    }
                    return rectGesture && super.dispatchTouchEvent(ev);
                }
            };
            webView.setBackgroundColor(Color.TRANSPARENT);
            WebSettings settings = webView.getSettings();
            settings.setJavaScriptEnabled(true);
            settings.setDomStorageEnabled(true);
            settings.setAllowFileAccess(false);
            settings.setAllowContentAccess(false);

            webView.addJavascriptInterface(new Object() {
                @JavascriptInterface
                public void sendAction(String action, String payload) {
                    if (listener != null && action != null) {
                        listener.onCefAction(action, payload != null ? payload : "");
                    }
                }
                @JavascriptInterface
                public void setInteractive(boolean v) { interactive = v; }
                // Old single-rect call: same as id 0
                @JavascriptInterface
                public void setTouchRect(float l, float t, float r, float b, boolean on) {
                    setRect(0, l, t, r, b, on);
                }
                @JavascriptInterface
                public void setTouchRectId(int id, float l, float t, float r, float b, boolean on) {
                    setRect(id, l, t, r, b, on);
                }
            }, "NexusCefBridge");

            webView.setWebViewClient(new WebViewClient() {
                @Override
                public void onPageFinished(WebView view, String url) { pageReady = true; }
            });

            // Lets us see JS errors in logcat/console and keeps alert()/prompt() from silently misbehaving.
            webView.setWebChromeClient(new WebChromeClient() {
                @Override
                public boolean onConsoleMessage(ConsoleMessage m) {
                    Log.d(TAG, m.message() + " (" + m.sourceId() + ":" + m.lineNumber() + ")");
                    return true;
                }
            });

            FrameLayout.LayoutParams params = new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.MATCH_PARENT
            );
            activity.addContentView(webView, params);
            webView.loadUrl("file:///android_asset/cef/index.html");
        });
    }

    private void setRect(int id, float l, float t, float r, float b, boolean on) {
        if (id < 0 || id >= MAX_RECTS) return;
        synchronized (rectLock) {
            rects[id][0] = l; rects[id][1] = t; rects[id][2] = r; rects[id][3] = b;
            rectOn[id] = on;
        }
    }

    private boolean hitRect(float x, float y) {
        synchronized (rectLock) {
            for (int i = 0; i < MAX_RECTS; i++) {
                if (rectOn[i] && x >= rects[i][0] && x <= rects[i][2] && y >= rects[i][1] && y <= rects[i][3]) {
                    return true;
                }
            }
        }
        return false;
    }

    public void dispatchEvent(final String jsonPayload) {
        mainHandler.post(() -> {
            if (webView == null || !pageReady || jsonPayload == null) return;
            updateInteractive(jsonPayload);
            String quoted = JSONObject.quote(jsonPayload);
            webView.evaluateJavascript("if (window.NexusCef) { window.NexusCef.dispatch(" + quoted + "); }", null);
        });
    }

    // NOTE: shop_*, dmv_* and door_* are intentionally NOT listed here.
    // Until their screens exist in the web pages, listing them would make the whole
    // screen swallow touches with nothing visible. New screens should call
    // NexusCefBridge.setInteractive(true/false) themselves once they are actually shown
    // (inventory.html does this through the nxInteractive message).
    private void updateInteractive(String json) {
        try {
            String t = new JSONObject(json).optString("type");
            switch (t) {
                case "auth_show": case "char_select": case "char_create":
                case "inv_open": case "phone_open": case "atm_open": case "garage_open":
                    interactive = true; break;
                case "auth_close": case "inv_close": case "phone_close":
                case "atm_close": case "garage_close":
                    interactive = false; break;
                default: break;
            }
        } catch (Exception ignored) {}
    }

    private boolean hitMk(float x, float y) {
        if (webView == null) return false;
        float r = 36f * webView.getResources().getDisplayMetrics().density;
        float[] a = mk;
        for (int i = 0; i + 1 < a.length; i += 2) {
            float dx = x - a[i], dy = y - a[i + 1];
            if (dx * dx + dy * dy < r * r) return true;
        }
        return false;
    }

    public void setMarkers(final String list) {
        if (webView == null || list == null) return;
        String clean = list.equals("-") ? "" : list;
        String[] recs = clean.isEmpty() ? new String[0] : clean.split(";");
        float[] a = new float[recs.length * 2];
        int n = 0;
        for (String rec : recs) {
            String[] p = rec.split(",");
            if (p.length < 3) continue;
            try {
                a[n++] = Float.parseFloat(p[1]);
                a[n++] = Float.parseFloat(p[2]);
            } catch (Exception ignored) {}
        }
        mk = Arrays.copyOf(a, n);
        float dpr = webView.getResources().getDisplayMetrics().density;
        final String js = "if (window.nxMarkers) window.nxMarkers(" + JSONObject.quote(clean) + ", " + dpr + ");";
        mainHandler.post(() -> {
            if (webView != null && pageReady) webView.evaluateJavascript(js, null);
        });
    }

    public void destroy() {
        mainHandler.post(() -> {
            if (webView != null) {
                webView.removeJavascriptInterface("NexusCefBridge");
                webView.destroy();
                webView = null;
                pageReady = false;
                interactive = false;
                mk = new float[0];
                synchronized (rectLock) {
                    for (int i = 0; i < MAX_RECTS; i++) rectOn[i] = false;
                }
            }
        });
    }
}

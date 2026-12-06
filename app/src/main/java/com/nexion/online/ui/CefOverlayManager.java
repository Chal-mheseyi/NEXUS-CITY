package com.nexion.online.ui;

import android.annotation.SuppressLint;
import android.app.Activity;
import android.graphics.Color;
import android.os.Handler;
import android.os.Looper;
import android.view.ViewGroup;
import android.webkit.JavascriptInterface;
import android.webkit.WebSettings;
import android.webkit.WebView;
import android.widget.FrameLayout;
import org.json.JSONObject;

public class CefOverlayManager {
    public interface ActionListener {
        void onCefAction(String action, String payload);
    }

    private final Activity activity;
    private final ActionListener listener;
    private final Handler mainHandler = new Handler(Looper.getMainLooper());
    private WebView webView;
    private boolean pageReady = false;
    private volatile boolean interactive = false;
    private volatile boolean rectOn = false, rectGesture = false;
    private volatile float rx0, ry0, rx1, ry1;

    public CefOverlayManager(Activity activity, ActionListener listener) {
        this.activity = activity;
        this.listener = listener;
    }

    @SuppressLint("SetJavaScriptEnabled")
    public void attach() {
        mainHandler.post(() -> {
            if (webView != null) return;
            webView = new WebView(activity) { @Override public boolean dispatchTouchEvent(android.view.MotionEvent ev) { if (interactive) return super.dispatchTouchEvent(ev); if (ev.getActionMasked() == android.view.MotionEvent.ACTION_DOWN) { rectGesture = rectOn && ev.getX() >= rx0 && ev.getX() <= rx1 && ev.getY() >= ry0 && ev.getY() <= ry1; } return rectGesture && super.dispatchTouchEvent(ev); } };
            webView.setBackgroundColor(Color.TRANSPARENT);
            webView.setLayerType(WebView.LAYER_TYPE_HARDWARE, null);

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
@JavascriptInterface public void setInteractive(boolean v) { interactive = v; }
@JavascriptInterface public void setTouchRect(float l, float t, float r, float b, boolean on) { rx0 = l; ry0 = t; rx1 = r; ry1 = b; rectOn = on; }
            }, "NexusCefBridge");

            webView.setWebViewClient(new android.webkit.WebViewClient() {
                @Override
                public void onPageFinished(WebView view, String url) {
                    pageReady = true;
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

    public void dispatchEvent(final String jsonPayload) {
        mainHandler.post(() -> {
            if (webView == null || !pageReady || jsonPayload == null) return;
            updateInteractive(jsonPayload);
            String quoted = JSONObject.quote(jsonPayload);
            webView.evaluateJavascript(
                "if (window.NexusCef) { window.NexusCef.dispatch(" + quoted + "); }",
                null
            );
        });
    }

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

    public void destroy() {
        mainHandler.post(() -> {
            if (webView != null) {
                webView.removeJavascriptInterface("NexusCefBridge");
                webView.destroy();
                webView = null;
                pageReady = false;
            }
        });
    }
}
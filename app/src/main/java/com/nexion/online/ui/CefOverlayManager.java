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

    public CefOverlayManager(Activity activity, ActionListener listener) {
        this.activity = activity;
        this.listener = listener;
    }

    @SuppressLint("SetJavaScriptEnabled")
    public void attach() {
        mainHandler.post(() -> {
            if (webView != null) return;
            webView = new WebView(activity);
            webView.setBackgroundColor(Color.TRANSPARENT);
            webView.setLayerType(WebView.LAYER_TYPE_HARDWARE, null);

            WebSettings settings = webView.getSettings();
            settings.setJavaScriptEnabled(true);
            settings.setDomStorageEnabled(false);
            settings.setAllowFileAccess(false);
            settings.setAllowContentAccess(false);

            webView.addJavascriptInterface(new Object() {
                @JavascriptInterface
                public void sendAction(String action, String payload) {
                    if (listener != null && action != null) {
                        listener.onCefAction(action, payload != null ? payload : "");
                    }
                }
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
            String quoted = JSONObject.quote(jsonPayload);
            webView.evaluateJavascript(
                "if (window.NexusCef) { window.NexusCef.dispatch(" + quoted + "); }",
                null
            );
        });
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
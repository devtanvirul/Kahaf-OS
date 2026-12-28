package com.devtanvirul.kahaf;

import android.app.AlertDialog;
import android.content.Context;
import android.content.Intent;
import android.graphics.Color;
import android.net.http.SslError;
import android.os.Bundle;
import android.text.InputType;
import android.webkit.CookieManager;
import android.webkit.HttpAuthHandler;
import android.webkit.RenderProcessGoneDetail;
import android.webkit.SslErrorHandler;
import android.webkit.WebResourceError;
import android.webkit.WebResourceRequest;
import android.webkit.WebResourceResponse;
import android.webkit.WebSettings;
import android.webkit.WebStorage;
import android.webkit.WebView;
import android.webkit.WebViewClient;
import android.widget.EditText;
import android.widget.LinearLayout;

/**
 * The page of a router behind this one: a customer's router or an access point.
 * It runs in a process of its own and reaches its own address only.
 */
public final class RouterPage extends Screen {
    private String url, host, accepted = "";
    private WebView web;
    private boolean failed;

    static Intent open(Context context, String url, String name) {
        return new Intent(context, RouterPage.class).putExtra("url", url).putExtra("name", name);
    }

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        url = String.valueOf(getIntent().getStringExtra("url"));
        host = Core.text("router-host", "", "", url);
        // Not after Android has ended this process: then the lock comes first.
        if (host.isEmpty() || state != null) {
            finish();
            return;
        }
        String name = getIntent().getStringExtra("name");
        title.setText((name == null || name.isEmpty() ? "Router page" : name) + "\n" + host);
        button(R.drawable.back, "Back to the panel", 0, this::back);
        button(R.drawable.again, "Load again", 2, this::load);
        // Some old pages need more than a web view can do, such as a download.
        button(R.drawable.browser, "Open in the browser", 3, () -> browser(url));
        Nets.choose(this);
        // Another router may have had this address before.
        CookieManager.getInstance().removeAllCookies(null);
        WebStorage.getInstance().deleteAllData();
        web = web(true);
        web.clearCache(true);
        // Old pages count on it and write in black, also when the phone is dark.
        web.setBackgroundColor(Color.WHITE);
        WebSettings set = web.getSettings();
        set.setUseWideViewPort(true);
        set.setLoadWithOverviewMode(true);
        set.setBuiltInZoomControls(true);
        set.setDisplayZoomControls(false);
        web.setWebViewClient(new Client());
        web.setWebChromeClient(new Chooser());
        web.setDownloadListener((from, agent, disposition, type, size) -> say("To save a file, use the browser button at the top."));
        load();
    }

    /** Back in time, so the panel does not ask for the fingerprint again. */
    private void back() {
        setResult(RESULT_OK);
        finish();
    }

    private void load() {
        failed = false;
        web.loadUrl(url);
    }

    private final class Client extends WebViewClient {
        @Override
        public boolean shouldOverrideUrlLoading(WebView view, WebResourceRequest request) {
            String to = request.getUrl().toString();
            // Links of our own page. A router that sends one gets no more than this.
            if (to.equals("https://app.invalid/again")) load();
            else if (to.equals("https://app.invalid/back")) back();
            else {
                String[] go = Core.ask("router-link", "", host, to);
                if (go.length == 1 && go[0].equals("stay")) return false;
                if (go.length == 1 && go[0].equals("browser") && request.hasGesture()) browser(to);
            }
            return true;
        }

        @Override
        public WebResourceResponse shouldInterceptRequest(WebView view, WebResourceRequest request) {
            return Core.yes("router-loads", "", host, request.getUrl().toString()) ? null : nothing();
        }

        @Override
        public void onReceivedSslError(WebView view, SslErrorHandler handler, SslError error) {
            String certificate = der(error.getCertificate());
            // LuCI of the owner's own router has a certificate that was compared.
            if (!certificate.isEmpty() && (certificate.equals(accepted) ||
                    Core.yes("trusted", Store.read(RouterPage.this, Store.SETTINGS), host, certificate))) {
                handler.proceed();
                return;
            }
            new AlertDialog.Builder(RouterPage.this)
                    .setTitle("Unknown certificate")
                    .setMessage("The router at " + host + " vouches for itself, as most routers do. The app cannot tell whether it is the right one. Go on only in your own network or through ZeroTier.")
                    .setPositiveButton("Go on", (dialog, which) -> {
                        accepted = certificate;
                        handler.proceed();
                    })
                    .setNegativeButton("Cancel", (dialog, which) -> handler.cancel())
                    .setOnCancelListener(dialog -> handler.cancel())
                    .show();
        }

        @Override
        public void onReceivedHttpAuthRequest(WebView view, HttpAuthHandler handler, String from, String realm) {
            EditText user = new EditText(RouterPage.this), password = new EditText(RouterPage.this);
            user.setHint("User name");
            password.setHint("Password");
            password.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_PASSWORD);
            LinearLayout box = new LinearLayout(RouterPage.this);
            box.setOrientation(LinearLayout.VERTICAL);
            box.setPadding(dp(20), dp(8), dp(20), 0);
            box.addView(user);
            box.addView(password);
            new AlertDialog.Builder(RouterPage.this)
                    .setTitle("Sign in to " + host)
                    .setView(box)
                    .setPositiveButton("Sign in", (dialog, which) -> handler.proceed(user.getText().toString(), password.getText().toString()))
                    .setNegativeButton("Cancel", (dialog, which) -> handler.cancel())
                    .setOnCancelListener(dialog -> handler.cancel())
                    .show();
        }

        @Override
        public void onReceivedError(WebView view, WebResourceRequest request, WebResourceError error) {
            if (!request.isForMainFrame() || failed) return;
            failed = true;
            show(view, Core.text("page-router", "", host));
        }

        @Override
        public boolean onRenderProcessGone(WebView view, RenderProcessGoneDetail detail) {
            back();
            return true;
        }
    }

    @Override
    protected void onResume() {
        super.onResume();
        // The lock is in the other window, so an old page does not stay on top of it.
        if (away() && Core.yes("locked", Store.read(this, Store.SETTINGS))) finish();
    }

    @Override
    @SuppressWarnings("deprecation")
    public void onBackPressed() {
        if (web != null && !failed && web.canGoBack()) web.goBack();
        else back();
    }

    @Override
    protected void onDestroy() {
        if (web != null) web.destroy();
        super.onDestroy();
    }
}

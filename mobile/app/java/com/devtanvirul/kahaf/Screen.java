package com.devtanvirul.kahaf;

import android.annotation.SuppressLint;
import android.app.Activity;
import android.content.ActivityNotFoundException;
import android.content.Context;
import android.content.Intent;
import android.content.res.Configuration;
import android.graphics.Color;
import android.graphics.Insets;
import android.net.Uri;
import android.net.http.SslCertificate;
import android.os.Build;
import android.os.Bundle;
import android.os.SystemClock;
import android.view.Gravity;
import android.view.View;
import android.view.WindowInsets;
import android.webkit.ServiceWorkerController;
import android.webkit.ValueCallback;
import android.webkit.WebChromeClient;
import android.webkit.WebResourceResponse;
import android.webkit.WebSettings;
import android.webkit.WebView;
import android.widget.FrameLayout;
import android.widget.ImageButton;
import android.widget.LinearLayout;
import android.widget.TextView;
import android.widget.Toast;
import java.io.ByteArrayInputStream;
import java.security.cert.CertificateEncodingException;
import java.security.cert.X509Certificate;

/** What both windows share: the strip on top, safe web views, choosing a file. */
abstract class Screen extends Activity {
    static final long AWAY = 60_000;
    private static final int PICK = 1;
    LinearLayout strip;
    TextView title;
    FrameLayout content;
    private long left;
    private ValueCallback<Uri[]> picking;

    /** Light or dark as chosen in the app, for the windows and what they show. */
    @Override
    protected void attachBaseContext(Context base) {
        super.attachBaseContext(base);
        String theme = Core.text("theme", Store.read(base, Store.SETTINGS));
        if (!theme.equals("light") && !theme.equals("dark")) return;
        Configuration own = new Configuration();
        own.fontScale = 0; // Only the theme. The rest follows the phone.
        own.uiMode = theme.equals("dark") ? Configuration.UI_MODE_NIGHT_YES : Configuration.UI_MODE_NIGHT_NO;
        applyOverrideConfiguration(own);
    }

    @Override
    @SuppressWarnings("deprecation") // Android 10 has only the older insets.
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setBackgroundColor(getColor(R.color.menu));
        strip = new LinearLayout(this);
        strip.setGravity(Gravity.CENTER_VERTICAL);
        title = new TextView(this);
        title.setTextColor(Color.WHITE);
        title.setTextSize(14);
        title.setMaxLines(2);
        title.setPadding(dp(16), dp(4), dp(8), dp(4));
        strip.addView(title, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1));
        content = new FrameLayout(this);
        root.addView(strip, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, dp(44)));
        root.addView(content, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 0, 1));
        // Bars, camera and keyboard.
        root.setOnApplyWindowInsetsListener((view, insets) -> {
            if (Build.VERSION.SDK_INT >= 30) {
                Insets in = insets.getInsets(WindowInsets.Type.systemBars() | WindowInsets.Type.displayCutout() | WindowInsets.Type.ime());
                view.setPadding(in.left, in.top, in.right, in.bottom);
                return WindowInsets.CONSUMED;
            }
            view.setPadding(insets.getSystemWindowInsetLeft(), insets.getSystemWindowInsetTop(), insets.getSystemWindowInsetRight(), insets.getSystemWindowInsetBottom());
            return insets.consumeSystemWindowInsets();
        });
        setContentView(root);
    }

    int dp(int n) {
        return Math.round(n * getResources().getDisplayMetrics().density);
    }

    ImageButton button(int icon, String name, int at, Runnable action) {
        ImageButton button = new ImageButton(this);
        button.setImageResource(icon);
        button.setContentDescription(name);
        button.setBackgroundColor(Color.TRANSPARENT);
        button.setOnClickListener(view -> action.run());
        strip.addView(button, at, new LinearLayout.LayoutParams(dp(48), dp(44)));
        return button;
    }

    /** A web view that cannot see files or other apps and reports nothing. */
    @SuppressLint("SetJavaScriptEnabled")
    WebView web(boolean script) {
        WebView view = new WebView(this);
        WebSettings set = view.getSettings();
        set.setJavaScriptEnabled(script);
        set.setDomStorageEnabled(script);
        set.setAllowFileAccess(false);
        set.setAllowContentAccess(false);
        set.setGeolocationEnabled(false);
        set.setMixedContentMode(WebSettings.MIXED_CONTENT_NEVER_ALLOW);
        set.setSupportMultipleWindows(false);
        // Such workers of a page would load behind the checks of the windows. The panel has none.
        ServiceWorkerController.getInstance().getServiceWorkerWebSettings().setBlockNetworkLoads(true);
        view.setBackgroundColor(getColor(R.color.base));
        // An invisible window of another app cannot steal a tap.
        view.setFilterTouchesWhenObscured(true);
        content.addView(view, new FrameLayout.LayoutParams(FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));
        return view;
    }

    static WebResourceResponse nothing() {
        return new WebResourceResponse("text/plain", "utf-8", 403, "Forbidden", null, new ByteArrayInputStream(new byte[0]));
    }

    /** The certificate as hex, or empty, which nobody trusts. */
    static String der(SslCertificate certificate) {
        X509Certificate one = certificate == null ? null : certificate.getX509Certificate();
        try {
            return one == null ? "" : Core.hex(one.getEncoded());
        } catch (CertificateEncodingException e) {
            return "";
        }
    }

    void show(WebView view, String page) {
        view.loadDataWithBaseURL("https://app.invalid/", page, "text/html", "utf-8", null);
    }

    void browser(String url) {
        launch(new Intent(Intent.ACTION_VIEW, Uri.parse(url)).addCategory(Intent.CATEGORY_BROWSABLE));
    }

    void launch(Intent intent) {
        try {
            startActivity(intent);
        } catch (ActivityNotFoundException e) {
            say("No app on this phone opens that.");
        }
    }

    void say(String text) {
        Toast.makeText(this, text, Toast.LENGTH_LONG).show();
    }

    /** The page asks for a file, such as a backup. The person picks it. */
    class Chooser extends WebChromeClient {
        @Override
        public boolean onShowFileChooser(WebView view, ValueCallback<Uri[]> chosen, FileChooserParams params) {
            if (picking != null) picking.onReceiveValue(null);
            picking = chosen;
            try {
                startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*"), PICK);
                return true;
            } catch (ActivityNotFoundException e) {
                picking = null;
                return false;
            }
        }
    }

    @Override
    protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        if (request != PICK || picking == null) return;
        picking.onReceiveValue(WebChromeClient.FileChooserParams.parseResult(result, data));
        picking = null;
    }

    @Override
    protected void onStop() {
        super.onStop();
        left = SystemClock.elapsedRealtime();
    }

    /** Gone for more than a minute. */
    boolean away() {
        return left != 0 && SystemClock.elapsedRealtime() - left > AWAY;
    }

    static void hide(View view, boolean hidden) {
        view.setVisibility(hidden ? View.GONE : View.VISIBLE);
    }
}

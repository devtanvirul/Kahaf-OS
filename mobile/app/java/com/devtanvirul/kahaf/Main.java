package com.devtanvirul.kahaf;

import android.Manifest;
import android.app.AlertDialog;
import android.app.KeyguardManager;
import android.app.NotificationManager;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.hardware.biometrics.BiometricManager;
import android.hardware.biometrics.BiometricPrompt;
import android.net.ConnectivityManager;
import android.net.LinkProperties;
import android.net.Network;
import android.net.NetworkCapabilities;
import android.net.NetworkRequest;
import android.net.Uri;
import android.net.http.SslError;
import android.os.Build;
import android.os.Bundle;
import android.os.CancellationSignal;
import android.os.Handler;
import android.os.Looper;
import android.provider.Settings;
import android.util.Base64;
import android.view.WindowManager;
import android.webkit.CookieManager;
import android.webkit.RenderProcessGoneDetail;
import android.webkit.SslErrorHandler;
import android.webkit.WebResourceError;
import android.webkit.WebResourceRequest;
import android.webkit.WebResourceResponse;
import android.webkit.WebStorage;
import android.webkit.WebView;
import android.webkit.WebViewClient;
import android.widget.Button;
import android.widget.ImageButton;
import java.io.IOException;
import java.io.OutputStream;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import org.json.JSONArray;
import org.json.JSONException;

/** The panel of the router, the few pages of the app itself, and the lock. */
public final class Main extends Screen {
    private static final int SAVE = 2, ROUTER = 3, NOTIFY = 4;
    /** Remembers the file that the panel offers. Its own rules forbid it to read one. */
    private static final String FILES = "(()=>{if(window.kahafFile)return;const f=window.kahafFile={};const c=URL.createObjectURL;" +
            "URL.createObjectURL=b=>{f.blob=b;f.text=null;return c.call(URL,b)};const k=HTMLAnchorElement.prototype.click;" +
            "HTMLAnchorElement.prototype.click=function(){if(this.download)f.name=this.download;return k.call(this)}})()";
    private static final String READ = "(()=>{const f=window.kahafFile;if(!f||!f.blob)return;const r=new FileReader();" +
            "r.onload=()=>{f.text=String(r.result).split(',')[1]||''};r.readAsDataURL(f.blob)})()";
    /** Closes what lies on top of the page, as the Escape key does on a computer. */
    private static final String BACK = "(()=>{const d=[...document.querySelectorAll('dialog[open]')].pop();" +
            "if(d){if(d.dispatchEvent(new Event('cancel',{cancelable:true})))d.close();return 1}" +
            "const m=document.querySelector('.menu-close');if(m&&m.offsetParent){m.click();return 1}return 0})()";
    /** The panel has a choice of its own. After one in the app it follows the app. */
    private static final String FOLLOW = "(()=>{const k='kahaf.theme';try{localStorage.setItem(k,'system')}catch{return}" +
            "dispatchEvent(new StorageEvent('storage',{key:k,newValue:'system'}))})()";
    /** The window is made again for another theme, without asking for the fingerprint. */
    private static boolean restyled, follow;
    private static final int PART = 256 * 1024;

    private final ExecutorService slow = Executors.newSingleThreadExecutor();
    private final Handler later = new Handler(Looper.getMainLooper());
    private WebView panel, pages;
    private Button unlock;
    private ImageButton gear;
    private boolean locked = true, asking, shown, back, set; // set: App settings are on the screen.
    /** The address that the panel was loaded from, or empty. */
    private String at = "";
    private String[] compare;
    private int round, crashes, scroll;
    private byte[] file;

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        gear = button(R.drawable.gear, "App settings", 1, this::settings);
        makePanel();
        makePages();
        unlock = new Button(this);
        unlock.setText("Unlock Kahaf OS");
        unlock.setAllCaps(false);
        unlock.setTextColor(getColor(R.color.foam));
        unlock.setBackgroundColor(getColor(R.color.menu));
        unlock.setOnClickListener(view -> ask());
        content.addView(unlock);
        if (restyled) locked = false;
        guard();
        cover();
        getSystemService(ConnectivityManager.class).registerNetworkCallback(
                new NetworkRequest.Builder().removeCapability(NetworkCapabilities.NET_CAPABILITY_NOT_VPN).build(), nets);
    }

    private String read() {
        return Store.read(this, Store.SETTINGS);
    }

    private boolean keep(String settings) {
        if (!settings.isEmpty() && Store.write(this, Store.SETTINGS, settings)) return true;
        say("The phone could not save this.");
        return false;
    }

    // The lock

    private boolean lockable() {
        return getSystemService(KeyguardManager.class).isDeviceSecure() && Core.yes("locked", read());
    }

    /** No picture of the panel in the list of recent apps. */
    private void guard() {
        boolean lock = lockable();
        if (Build.VERSION.SDK_INT >= 33) setRecentsScreenshotEnabled(!lock);
        else if (lock) getWindow().addFlags(WindowManager.LayoutParams.FLAG_SECURE);
        else getWindow().clearFlags(WindowManager.LayoutParams.FLAG_SECURE);
    }

    private void cover() {
        hide(unlock, !locked);
        hide(gear, locked);
        hide(panel, locked || !shown);
        hide(pages, locked || shown);
        if (locked) title.setText(R.string.app_name);
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (away() && !back) locked = true;
        back = false;
        if (!lockable()) locked = false;
        cover();
        if (locked) ask();
        else if (restyled) settings();
        else enter();
        restyled = false;
    }

    @SuppressWarnings("deprecation") // Android 10 has only the older way.
    private void ask() {
        if (asking) return;
        asking = true;
        BiometricPrompt.Builder prompt = new BiometricPrompt.Builder(this).setTitle("Unlock Kahaf OS");
        if (Build.VERSION.SDK_INT >= 30) prompt.setAllowedAuthenticators(BiometricManager.Authenticators.BIOMETRIC_WEAK | BiometricManager.Authenticators.DEVICE_CREDENTIAL);
        else prompt.setDeviceCredentialAllowed(true);
        prompt.build().authenticate(new CancellationSignal(), getMainExecutor(), new BiometricPrompt.AuthenticationCallback() {
            @Override
            public void onAuthenticationSucceeded(BiometricPrompt.AuthenticationResult result) {
                asking = locked = false;
                cover();
                enter();
            }

            @Override
            public void onAuthenticationError(int code, CharSequence text) {
                asking = false; // The button asks again.
            }
        });
    }

    // Finding the router

    private void enter() {
        if (!Core.yes("ready", read())) page(Core.text("page-connect", read()), "Kahaf OS");
        else if (at.isEmpty()) find(false);
        else if (away()) find(true);
    }

    /** Quietly: the panel stays on the screen and in place while it still answers. */
    private void find(boolean quiet) {
        int mine = ++round;
        String settings = read(), used = quiet ? at : "";
        if (!quiet) page(Core.text("page-waiting"), "Kahaf OS");
        slow.execute(() -> {
            Nets.choose(this);
            String[] found = Core.ask("find", settings, used);
            later.post(() -> {
                if (mine == round && !isDestroyed()) arrive(found, quiet);
            });
        });
    }

    private void arrive(String[] found, boolean quiet) {
        String what = found.length == 0 ? "" : found[0];
        if (what.equals("at") && found.length == 3) {
            boolean same = quiet && at.equals(found[1]);
            at = found[1];
            shown = true;
            title.setText(found[2].equals("home") ? "At home" : "From outside · ZeroTier");
            if (!same) {
                panel.clearSslPreferences();
                panel.loadUrl("https://" + at + ":8443/");
            }
            cover();
        } else if (what.equals("compare") && found.length == 5) {
            compare = found;
            page(found[4], "Kahaf OS");
        } else if (what.equals("trouble") && found.length == 2) page(found[1], "Not connected");
        else page(Core.text("page-connect", read()), "Kahaf OS");
    }

    /** One of the app's own pages instead of the panel. */
    private void page(String html, String name) {
        shown = set = false;
        title.setText(name);
        show(pages, html);
        cover();
    }

    private void lost() {
        at = "";
        find(false);
    }

    private final ConnectivityManager.NetworkCallback nets = new ConnectivityManager.NetworkCallback() {
        private void changed() {
            // Several of these come at once.
            later.removeCallbacks(again);
            later.postDelayed(again, 1500);
        }

        private final Runnable again = () -> {
            if (hasWindowFocus() && !locked && shown && !at.isEmpty()) find(true);
        };

        @Override
        public void onLinkPropertiesChanged(Network network, LinkProperties link) {
            changed();
        }

        @Override
        public void onLost(Network network) {
            changed();
        }
    };

    // The app's own pages

    private void settings() {
        round++; // A search that still runs must not take this page away.
        String secure = getSystemService(KeyguardManager.class).isDeviceSecure() ? "yes" : "no";
        page(Core.text("page-settings", read(), version(), secure, allowed() ? "yes" : "no", Store.read(this, Store.MEMORY)), "App settings");
        set = true;
    }

    private String version() {
        try {
            return getPackageManager().getPackageInfo(getPackageName(), 0).versionName;
        } catch (PackageManager.NameNotFoundException e) {
            return "";
        }
    }

    private boolean allowed() {
        return getSystemService(NotificationManager.class).areNotificationsEnabled();
    }

    private final class Pages extends WebViewClient {
        @Override
        public boolean shouldOverrideUrlLoading(WebView view, WebResourceRequest request) {
            Uri to = request.getUrl();
            if (!"app.invalid".equals(to.getHost()) || to.getPath() == null) return true;
            switch (to.getPath()) {
                case "/open" -> {
                    if (at.isEmpty()) find(false);
                    else {
                        shown = true;
                        cover();
                        find(true);
                    }
                }
                case "/connect", "/different" -> page(Core.text("page-connect", read()), "Kahaf OS");
                case "/settings" -> settings();
                case "/save" -> {
                    String[] saved = Core.ask("save", read(), part(to, "home"), part(to, "remote"));
                    if (saved.length != 2) say("The phone could not save this.");
                    else if (saved[0].equals("wrong")) page(saved[1], "Kahaf OS");
                    else if (keep(saved[1])) lost();
                }
                case "/same" -> {
                    // What was on the screen, not what the router says now.
                    String[] seen = compare;
                    compare = null;
                    if (seen != null && keep(Core.text("confirm", read(), seen[1], seen[2], seen[3]))) lost();
                }
                case "/switch" -> {
                    if (keep(Core.text("switch", read(), String.valueOf(to.getQuery())))) {
                        guard();
                        Look.plan(Main.this);
                    }
                    scroll = view.getScrollY();
                    settings();
                }
                case "/theme" -> {
                    String before = Core.text("theme", read()), now = String.valueOf(to.getQuery());
                    if (now.equals(before) || !keep(Core.text("theme", read(), now))) return true;
                    restyled = follow = true;
                    recreate();
                }
                case "/allow" -> allow();
                case "/zerotier" -> {
                    Intent open = getPackageManager().getLaunchIntentForPackage("com.zerotier.one");
                    if (open == null) say("ZeroTier is not installed on this phone.");
                    else launch(open);
                }
                case "/update" -> browser("https://github.com/devtanvirul/kahaf-os/releases");
                case "/forget" -> new AlertDialog.Builder(Main.this)
                        .setTitle("Sign out and forget?")
                        .setMessage("The app starts again as on the first day. Nothing changes on the router. If this phone was lost or copied, also choose a new panel password: only that ends its key.")
                        .setPositiveButton("Forget", (dialog, which) -> forget())
                        .setNegativeButton("Cancel", null)
                        .show();
                default -> { }
            }
            return true;
        }

        /** The switch that was pressed stays where it is. */
        @Override
        public void onPageFinished(WebView view, String url) {
            int to = scroll;
            scroll = 0;
            if (to > 0) view.postVisualStateCallback(0, new WebView.VisualStateCallback() {
                @Override
                public void onComplete(long id) {
                    view.scrollTo(0, to);
                }
            });
        }

        @Override
        public WebResourceResponse shouldInterceptRequest(WebView view, WebResourceRequest request) {
            // The page itself comes this way. It holds nothing else.
            return "data".equals(request.getUrl().getScheme()) ? null : nothing();
        }

        @Override
        public boolean onRenderProcessGone(WebView view, RenderProcessGoneDetail detail) {
            broken(view);
            return true;
        }

        private String part(Uri uri, String name) {
            String value = uri.getQueryParameter(name);
            return value == null ? "" : value;
        }
    }

    private void makePages() {
        pages = web(false);
        pages.getSettings().setBlockNetworkLoads(true);
        pages.setWebViewClient(new Pages());
    }

    /** Android ended the process that draws both, often because the phone needed the memory. */
    private void broken(WebView view) {
        content.removeView(view);
        view.destroy();
        if (view == panel) makePanel();
        else makePages();
        unlock.bringToFront();
        // Not for ever, if the web view of this phone is damaged.
        if (++crashes > 6) finish();
        else if (locked) {
            at = "";
            cover();
        } else lost();
    }

    private void forget() {
        Store.clear(this);
        Look.plan(this);
        CookieManager.getInstance().removeAllCookies(null);
        CookieManager.getInstance().flush();
        WebStorage.getInstance().deleteAllData();
        panel.clearCache(true);
        panel.loadUrl("about:blank");
        getSystemService(NotificationManager.class).cancelAll();
        lost();
    }

    private void allow() {
        // Android asks once or twice. After that only its settings help.
        if (Build.VERSION.SDK_INT >= 33 && checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED
                && (shouldShowRequestPermissionRationale(Manifest.permission.POST_NOTIFICATIONS) || !asked))
            requestPermissions(new String[] {Manifest.permission.POST_NOTIFICATIONS}, NOTIFY);
        else launch(new Intent(Settings.ACTION_APP_NOTIFICATION_SETTINGS).putExtra(Settings.EXTRA_APP_PACKAGE, getPackageName()));
        asked = true;
    }

    private boolean asked;

    @Override
    public void onRequestPermissionsResult(int request, String[] names, int[] results) {
        if (request == NOTIFY && !shown) settings();
    }

    // The panel

    private void makePanel() {
        panel = web(true);
        // host/pocket.js looks for this name.
        panel.getSettings().setUserAgentString(panel.getSettings().getUserAgentString() + " KahafApp/" + version());
        panel.setWebViewClient(new Panel());
        panel.setWebChromeClient(new Chooser());
        panel.setDownloadListener((from, agent, disposition, type, size) -> {
            if (!from.startsWith("blob:")) say("The app needs no such file.");
            else {
                panel.evaluateJavascript(READ, null);
                collect(new StringBuilder(), 0);
            }
        });
    }

    private final class Panel extends WebViewClient {
        @Override
        public boolean shouldOverrideUrlLoading(WebView view, WebResourceRequest request) {
            String to = request.getUrl().toString();
            String[] go = Core.ask("panel-link", "", at, to);
            switch (go.length == 0 ? "" : go[0]) {
                case "stay" -> {
                    return false;
                }
                case "router" -> router(to);
                case "browser" -> browser(to);
                case "key" -> {
                    String settings = Core.text("key", read(), go[1]);
                    if (!settings.isEmpty() && keep(settings)) {
                        Look.plan(Main.this);
                        if (!allowed() && !asked) allow();
                    }
                }
                default -> { }
            }
            return true;
        }

        @Override
        public WebResourceResponse shouldInterceptRequest(WebView view, WebResourceRequest request) {
            return Core.yes("panel-loads", "", at, request.getUrl().toString()) ? null : nothing();
        }

        /** Android trusts no router. The owner's code decides, for every new certificate. */
        @Override
        public void onReceivedSslError(WebView view, SslErrorHandler handler, SslError error) {
            if (Core.yes("trusted", read(), at, der(error.getCertificate()))) handler.proceed();
            else {
                handler.cancel();
                lost();
            }
        }

        @Override
        public void onPageFinished(WebView view, String url) {
            view.evaluateJavascript(FILES, null);
            if (follow) view.evaluateJavascript(FOLLOW, null);
            follow = false;
            CookieManager.getInstance().flush();
        }

        @Override
        public void onReceivedError(WebView view, WebResourceRequest request, WebResourceError error) {
            if (request.isForMainFrame() && !at.isEmpty()) lost();
        }

        @Override
        public boolean onRenderProcessGone(WebView view, RenderProcessGoneDetail detail) {
            broken(view);
            return true;
        }
    }

    /** A customer's router or an access point, named as on the Devices page. */
    private void router(String url) {
        String find = "(()=>{const a=[...document.links].find(a=>a.href===" + org.json.JSONObject.quote(url) + ");" +
                "return a?a.getAttribute('aria-label')||'':''})()";
        panel.evaluateJavascript(find, value -> {
            String name = text(value).replaceFirst("^Open router page of ", "").replaceFirst(", [0-9A-Fa-f:]{17}$", "");
            startActivityForResult(RouterPage.open(this, url, name), ROUTER);
        });
    }

    private static String text(String json) {
        try {
            return new JSONArray("[" + json + "]").optString(0, "");
        } catch (JSONException e) {
            return "";
        }
    }

    /** Brings a file of the panel over in parts, then asks where to save it. */
    private void collect(StringBuilder got, int tries) {
        String part = "(()=>{const f=window.kahafFile;return f&&f.text!=null?[f.name||'',f.text.length,f.text.substr(" + got.length() + "," + PART + ")]:null})()";
        panel.evaluateJavascript(part, value -> {
            try {
                if (value == null || value.equals("null")) {
                    if (tries < 40) later.postDelayed(() -> collect(got, tries + 1), 250);
                    else say("The file could not be read.");
                    return;
                }
                JSONArray answer = new JSONArray(value);
                got.append(answer.getString(2));
                if (got.length() < answer.getInt(1) && !answer.getString(2).isEmpty()) {
                    collect(got, 0);
                    return;
                }
                file = Base64.decode(got.toString(), Base64.DEFAULT);
                String name = answer.getString(0).replaceAll("[^A-Za-z0-9._-]", "");
                startActivityForResult(new Intent(Intent.ACTION_CREATE_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE)
                        .setType("application/octet-stream").putExtra(Intent.EXTRA_TITLE, name.isEmpty() ? "kahaf-file" : name), SAVE);
            } catch (JSONException | IllegalArgumentException | android.content.ActivityNotFoundException e) {
                say("The file could not be read.");
            }
        });
    }

    @Override
    protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        if (request == ROUTER) back = result == RESULT_OK;
        if (request != SAVE) return;
        byte[] bytes = file;
        file = null;
        if (result != RESULT_OK || data == null || data.getData() == null || bytes == null) {
            say("Not saved.");
            return;
        }
        try (OutputStream out = getContentResolver().openOutputStream(data.getData(), "wt")) {
            if (out == null) throw new IOException();
            out.write(bytes);
            say("Saved.");
        } catch (IOException | SecurityException e) {
            say("The file could not be saved.");
        }
    }

    @Override
    @SuppressWarnings("deprecation")
    public void onBackPressed() {
        if (locked) moveTaskToBack(true);
        else if (!shown && !at.isEmpty()) {
            shown = true;
            cover();
            find(true);
        } else if (shown) panel.evaluateJavascript(BACK, value -> {
            if (!"1".equals(value)) moveTaskToBack(true);
        });
        else if (set) enter(); // Without a panel behind, as after another theme.
        else moveTaskToBack(true);
    }

    @Override
    protected void onPause() {
        super.onPause();
        CookieManager.getInstance().flush();
    }

    @Override
    protected void onDestroy() {
        getSystemService(ConnectivityManager.class).unregisterNetworkCallback(nets);
        later.removeCallbacksAndMessages(null);
        slow.shutdownNow();
        panel.destroy();
        pages.destroy();
        super.onDestroy();
    }
}

package com.devtanvirul.kahaf;

import android.app.Application;
import android.webkit.WebView;

public final class App extends Application {
    @Override
    public void onCreate() {
        super.onCreate();
        // Before the first web view of that process. Cookies and storage of the
        // panel are in another folder, which the router process never opens.
        if (getProcessName().endsWith(":router")) WebView.setDataDirectorySuffix("router");
    }
}

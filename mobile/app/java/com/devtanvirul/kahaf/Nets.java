package com.devtanvirul.kahaf;

import android.content.Context;
import android.net.ConnectivityManager;
import android.net.LinkAddress;
import android.net.LinkProperties;
import android.net.Network;
import android.net.NetworkCapabilities;
import java.net.Inet4Address;

/** What the phone is connected to. */
final class Nets {
    private Nets() {}

    @SuppressWarnings("deprecation") // The newer way answers later, a look needs it now.
    private static Network[] all(ConnectivityManager manager) {
        return manager.getAllNetworks();
    }

    /** "address/prefix" of every network, for core/src/net.rs. */
    static String list(Context context) {
        ConnectivityManager manager = context.getSystemService(ConnectivityManager.class);
        StringBuilder out = new StringBuilder();
        for (Network network : all(manager)) out.append(own(manager, network));
        return out.toString();
    }

    private static String own(ConnectivityManager manager, Network network) {
        LinkProperties link = manager.getLinkProperties(network);
        StringBuilder out = new StringBuilder();
        if (link != null) for (LinkAddress one : link.getLinkAddresses())
            if (one.getAddress() instanceof Inet4Address) out.append(one).append(' ');
        return out.toString();
    }

    /**
     * Without internet at home, Android sends everything over mobile data, and
     * the router next to the phone could not be reached just when it matters.
     * So this process uses the Wi-Fi that holds the router's address. A tunnel
     * is left alone.
     */
    static void choose(Context context) {
        ConnectivityManager manager = context.getSystemService(ConnectivityManager.class);
        String home = Core.text("home", Store.read(context, Store.SETTINGS));
        Network active = manager.getActiveNetwork(), wanted = null;
        if (!home.isEmpty() && !tunnel(manager, active)) for (Network network : all(manager))
            if (!network.equals(active) && !tunnel(manager, network) && Core.yes("way", own(manager, network), home)) wanted = network;
        manager.bindProcessToNetwork(wanted);
    }

    private static boolean tunnel(ConnectivityManager manager, Network network) {
        NetworkCapabilities can = network == null ? null : manager.getNetworkCapabilities(network);
        return can != null && can.hasTransport(NetworkCapabilities.TRANSPORT_VPN);
    }
}

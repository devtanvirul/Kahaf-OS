package com.devtanvirul.kahaf;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.job.JobInfo;
import android.app.job.JobParameters;
import android.app.job.JobScheduler;
import android.app.job.JobService;
import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.net.NetworkCapabilities;
import android.net.NetworkRequest;
import java.util.Calendar;

/** The look in the background, about every 15 minutes, which is the least that Android allows. */
public final class Look extends JobService {
    private static final int JOB = 1;

    /** Starts or stops it, whichever the settings ask for. */
    static void plan(Context context) {
        JobScheduler jobs = context.getSystemService(JobScheduler.class);
        if (!Core.yes("watching", Store.read(context, Store.SETTINGS))) jobs.cancel(JOB);
        else if (jobs.getPendingJob(JOB) == null) jobs.schedule(new JobInfo.Builder(JOB, new ComponentName(context, Look.class))
                .setPeriodic(15 * 60_000L)
                // The usual NETWORK_TYPE_ANY waits for a tested way to the internet. Then
                // nobody would hear that the internet line of the router is down.
                .setRequiredNetwork(new NetworkRequest.Builder().removeCapability(NetworkCapabilities.NET_CAPABILITY_NOT_VPN).build())
                .setPersisted(true)
                .build());
    }

    @Override
    public boolean onStartJob(JobParameters job) {
        new Thread(() -> {
            look(this);
            jobFinished(job, false);
        }).start();
        return true;
    }

    @Override
    public boolean onStopJob(JobParameters job) {
        return false; // The next one comes anyway.
    }

    private static synchronized void look(Context context) {
        Nets.choose(context);
        String settings = Store.read(context, Store.SETTINGS);
        int hour = Calendar.getInstance().get(Calendar.HOUR_OF_DAY);
        String[] told = Core.ask("check", settings, Store.read(context, Store.MEMORY), Nets.list(context), String.valueOf(hour));
        // Saved first: rather one notification lost than the same one for ever.
        if (told.length == 0 || !settings.equals(Store.read(context, Store.SETTINGS)) || !Store.write(context, Store.MEMORY, told[0])) return;
        for (int i = 1; i + 2 < told.length; i += 3) show(context, told[i], told[i + 1], told[i + 2]);
    }

    private static void show(Context context, String kind, String title, String text) {
        NotificationManager manager = context.getSystemService(NotificationManager.class);
        if (title.isEmpty()) {
            manager.cancel(kind, 1);
            return;
        }
        String channel = kind.equals("customers") ? "Customers" : kind.equals("payments") ? "Payments to check" : kind.equals("devices") ? "New devices" : "Router and line";
        manager.createNotificationChannel(new NotificationChannel(channel, channel, NotificationManager.IMPORTANCE_DEFAULT));
        PendingIntent open = PendingIntent.getActivity(context, 0, new Intent(context, Main.class), PendingIntent.FLAG_IMMUTABLE);
        manager.notify(kind, 1, new Notification.Builder(context, channel)
                .setSmallIcon(R.drawable.small)
                .setColor(context.getColor(R.color.menu))
                .setContentTitle(title)
                .setContentText(text)
                .setContentIntent(open)
                .setAutoCancel(true)
                .build());
    }
}

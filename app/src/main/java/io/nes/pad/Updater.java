package io.nes.pad;

import android.app.Activity;
import android.app.AlertDialog;
import android.app.PendingIntent;
import android.content.Intent;
import android.content.pm.PackageInstaller;
import android.net.Uri;
import android.os.Build;
import android.provider.Settings;
import android.widget.Toast;
import java.io.*;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.charset.StandardCharsets;
import org.json.JSONArray;
import org.json.JSONObject;

/** Обновление из GitHub Releases. Репозиторий должен быть публичным. */
final class Updater {
    private static final String STATUS = "io.nes.pad.INSTALL_STATUS";
    private final Activity app;
    private boolean busy;

    Updater(Activity app) { this.app = app; }

    void check(boolean manual) {
        if (BuildConfig.REPO.isEmpty() || busy) return;
        busy = true;
        new Thread(() -> {
            try {
                HttpURLConnection c = open("https://api.github.com/repos/" + BuildConfig.REPO + "/releases/latest");
                ByteArrayOutputStream out = new ByteArrayOutputStream();
                try (InputStream in = c.getInputStream()) { copy(in, out); }
                JSONObject rel = new JSONObject(new String(out.toByteArray(), StandardCharsets.UTF_8));
                String tag = rel.getString("tag_name");
                int version = Integer.parseInt(tag.substring(tag.lastIndexOf('.') + 1));
                JSONArray assets = rel.getJSONArray("assets");
                String url = null;
                for (int i = 0; i < assets.length(); i++) {
                    JSONObject a = assets.getJSONObject(i);
                    if (a.getString("name").endsWith(".apk")) url = a.getString("browser_download_url");
                }
                final String apk = url;
                done(() -> {
                    if (version <= BuildConfig.VERSION_CODE || apk == null) {
                        if (manual) toast("Установлена последняя версия");
                        return;
                    }
                    new AlertDialog.Builder(app).setTitle("Доступно обновление " + tag)
                            .setPositiveButton("Обновить", (d, w) -> install(apk))
                            .setNegativeButton("Позже", null).show();
                });
            } catch (Exception e) {
                done(() -> { if (manual) toast("Не удалось проверить: " + e.getMessage()); });
            }
        }).start();
    }

    private void install(String url) {
        if (!app.getPackageManager().canRequestPackageInstalls()) {
            toast("Разрешите установку и повторите обновление из меню");
            app.startActivity(new Intent(Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES,
                    Uri.parse("package:" + app.getPackageName())));
            return;
        }
        if (busy) return;
        busy = true;
        toast("Скачиваю…");
        new Thread(() -> {
            PackageInstaller installer = app.getPackageManager().getPackageInstaller();
            int id = -1;
            try {
                id = installer.createSession(new PackageInstaller.SessionParams(
                        PackageInstaller.SessionParams.MODE_FULL_INSTALL));
                try (PackageInstaller.Session s = installer.openSession(id)) {
                    HttpURLConnection c = open(url);
                    try (InputStream in = c.getInputStream();
                         OutputStream out = s.openWrite("app.apk", 0, c.getContentLengthLong())) {
                        copy(in, out);
                        s.fsync(out);
                    }
                    int flags = PendingIntent.FLAG_UPDATE_CURRENT
                            | (Build.VERSION.SDK_INT >= 31 ? PendingIntent.FLAG_MUTABLE : 0);
                    Intent i = new Intent(app, MainActivity.class).setAction(STATUS);
                    s.commit(PendingIntent.getActivity(app, id, i, flags).getIntentSender());
                }
                done(() -> { });
            } catch (Exception e) {
                if (id >= 0) try { installer.abandonSession(id); } catch (Exception ignored) { }
                done(() -> toast("Ошибка обновления: " + e.getMessage()));
            }
        }).start();
    }

    void onInstallStatus(Intent i) {
        if (!STATUS.equals(i.getAction())) return;
        int status = i.getIntExtra(PackageInstaller.EXTRA_STATUS, -999);
        if (status == PackageInstaller.STATUS_PENDING_USER_ACTION) {
            Intent confirm = i.getParcelableExtra(Intent.EXTRA_INTENT);
            if (confirm != null) app.startActivity(confirm);
        } else if (status != PackageInstaller.STATUS_SUCCESS) {
            toast("Не установлено: " + i.getStringExtra(PackageInstaller.EXTRA_STATUS_MESSAGE));
        }
    }

    private static HttpURLConnection open(String url) throws IOException {
        HttpURLConnection c = (HttpURLConnection) new URL(url).openConnection();
        c.setConnectTimeout(10000);
        c.setReadTimeout(30000);
        c.setRequestProperty("User-Agent", "nes-pad");
        if (c.getResponseCode() != 200) throw new IOException("HTTP " + c.getResponseCode());
        return c;
    }

    private static void copy(InputStream in, OutputStream out) throws IOException {
        byte[] b = new byte[16384];
        for (int n; (n = in.read(b)) > 0; ) out.write(b, 0, n);
    }

    private void done(Runnable r) {
        app.runOnUiThread(() -> {
            busy = false;
            if (!app.isFinishing()) r.run();
        });
    }

    private void toast(String s) { Toast.makeText(app, s, Toast.LENGTH_LONG).show(); }
}

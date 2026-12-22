package io.nes.pad;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.media.AudioAttributes;
import android.media.AudioFormat;
import android.media.AudioTrack;
import android.net.Uri;
import android.os.Bundle;
import android.view.KeyEvent;
import android.view.View;
import android.view.WindowManager;
import android.widget.Toast;
import java.io.*;
import java.nio.file.Files;
import java.util.zip.CRC32;

public class MainActivity extends Activity {
    private static final int PICK = 1, RATE = 22050;
    private final Object lock = new Object();
    private EmuView view;
    private Updater updater;
    private Thread thread;
    private volatile boolean running, mute, loaded;
    private volatile int keys;
    private File save;

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        view = new EmuView(this, this::menu);
        setContentView(view);
        updater = new Updater(this);
        File last = new File(getFilesDir(), "last.nes");
        if (last.exists()) {
            try { load(Files.readAllBytes(last.toPath())); }
            catch (IOException e) { toast(e.getMessage()); }
        }
        updater.check(false);
    }

    private void menu() {
        String[] items = {"Открыть ROM (.nes)", "Перезапустить игру",
                mute ? "Включить звук" : "Выключить звук", "Проверить обновление"};
        new AlertDialog.Builder(this)
                .setTitle("NES Pad " + BuildConfig.VERSION_NAME)
                .setItems(items, (d, i) -> {
                    if (i == 0) {
                        startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT)
                                .addCategory(Intent.CATEGORY_OPENABLE).setType("*/*"), PICK);
                    } else if (i == 1) {
                        synchronized (lock) { Core.reset(); }
                    } else if (i == 2) {
                        mute = !mute;
                    } else {
                        updater.check(true);
                    }
                }).show();
    }

    @Override protected void onActivityResult(int req, int res, Intent data) {
        if (req != PICK || res != RESULT_OK || data == null) return;
        Uri uri = data.getData();
        try (InputStream in = getContentResolver().openInputStream(uri)) {
            ByteArrayOutputStream out = new ByteArrayOutputStream();
            byte[] buf = new byte[16384];
            for (int n; (n = in.read(buf)) > 0; ) {
                out.write(buf, 0, n);
                if (out.size() > 4 << 20) throw new IOException("Файл слишком большой");
            }
            byte[] rom = out.toByteArray();
            if (load(rom)) Files.write(new File(getFilesDir(), "last.nes").toPath(), rom);
        } catch (IOException e) {
            toast(e.getMessage());
        }
    }

    private boolean load(byte[] rom) {
        synchronized (lock) {
            persist();
            String error = Core.load(rom);
            if (error != null) { toast(error); return false; }
            CRC32 crc = new CRC32();
            crc.update(rom);
            save = new File(getFilesDir(), Long.toHexString(crc.getValue()) + ".sav");
            if (save.exists()) {
                try { Core.restoreSave(Files.readAllBytes(save.toPath())); }
                catch (IOException e) { toast("Сейв не прочитан"); }
            }
            loaded = true;
            return true;
        }
    }

    private void persist() {
        synchronized (lock) {
            byte[] data = save == null ? null : Core.takeSave();
            if (data == null) return;
            try { Files.write(save.toPath(), data); }
            catch (IOException e) { runOnUiThread(() -> toast("Сейв не записан")); }
        }
    }

    private void emulate() {
        int min = AudioTrack.getMinBufferSize(RATE, AudioFormat.CHANNEL_OUT_MONO,
                AudioFormat.ENCODING_PCM_16BIT);
        AudioTrack track = new AudioTrack.Builder()
                .setAudioAttributes(new AudioAttributes.Builder()
                        .setUsage(AudioAttributes.USAGE_GAME).build())
                .setAudioFormat(new AudioFormat.Builder().setSampleRate(RATE)
                        .setChannelMask(AudioFormat.CHANNEL_OUT_MONO)
                        .setEncoding(AudioFormat.ENCODING_PCM_16BIT).build())
                .setBufferSizeInBytes(Math.max(min, 367 * 2 * 4))
                .build();
        track.play();
        int[] pixels = new int[256 * 240];
        short[] audio = new short[512];
        double acc = 0;
        long next = System.nanoTime();
        int frames = 0;
        while (running) {
            acc += RATE / 60.0988;
            int n = (int) acc;
            acc -= n;
            if (loaded) {
                synchronized (lock) { Core.frame(view.pad() | keys, pixels, audio, n); }
                view.show(pixels);
                if (++frames % 1800 == 0) persist();
                if (mute) java.util.Arrays.fill(audio, (short) 0);
                track.write(audio, 0, n);      // блокируется, когда буфер полон
            }
            next += 16_639_000L;               // страховка, если звук не держит темп
            long wait = (next - System.nanoTime()) / 1_000_000L;
            if (wait > 0) {
                try { Thread.sleep(wait); } catch (InterruptedException e) { break; }
            } else if (wait < -100) {
                next = System.nanoTime();
            }
        }
        track.release();
    }

    @Override protected void onResume() {
        super.onResume();
        getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                | View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION);
        running = true;
        thread = new Thread(this::emulate, "emu");
        thread.start();
    }

    @Override protected void onPause() {
        running = false;
        try { thread.join(); } catch (InterruptedException ignored) { }
        keys = 0;
        persist();
        super.onPause();
    }

    @Override protected void onNewIntent(Intent i) {
        super.onNewIntent(i);
        updater.onInstallStatus(i);
    }

    // физические клавиатуры и геймпады
    @Override public boolean dispatchKeyEvent(KeyEvent e) {
        int bit;
        switch (e.getKeyCode()) {
            case KeyEvent.KEYCODE_BUTTON_A: case KeyEvent.KEYCODE_X: bit = 128; break;
            case KeyEvent.KEYCODE_BUTTON_B: case KeyEvent.KEYCODE_BUTTON_X: case KeyEvent.KEYCODE_Z: bit = 64; break;
            case KeyEvent.KEYCODE_BUTTON_SELECT: case KeyEvent.KEYCODE_SHIFT_RIGHT: bit = 32; break;
            case KeyEvent.KEYCODE_BUTTON_START: case KeyEvent.KEYCODE_ENTER: bit = 16; break;
            case KeyEvent.KEYCODE_DPAD_UP: bit = 8; break;
            case KeyEvent.KEYCODE_DPAD_DOWN: bit = 4; break;
            case KeyEvent.KEYCODE_DPAD_LEFT: bit = 2; break;
            case KeyEvent.KEYCODE_DPAD_RIGHT: bit = 1; break;
            default: return super.dispatchKeyEvent(e);
        }
        if (e.getAction() == KeyEvent.ACTION_DOWN) keys |= bit; else keys &= ~bit;
        return true;
    }

    private void toast(String s) { Toast.makeText(this, s, Toast.LENGTH_LONG).show(); }
}

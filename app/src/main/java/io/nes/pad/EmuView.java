package io.nes.pad;

import android.content.Context;
import android.graphics.*;
import android.view.MotionEvent;
import android.view.View;

/** Экран игры и сенсорный геймпад с мультитачем. */
final class EmuView extends View {
    private final Bitmap frame = Bitmap.createBitmap(256, 240, Bitmap.Config.ARGB_8888);
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG), pixel = new Paint();
    private final RectF screen = new RectF(), select = new RectF(), start = new RectF(), menu = new RectF();
    private final Runnable onMenu;
    private float dx, dy, dr, ax, ay, bx, by, br;
    private volatile int pad;

    EmuView(Context c, Runnable onMenu) {
        super(c);
        this.onMenu = onMenu;
    }

    int pad() { return pad; }

    void show(int[] pixels) {
        synchronized (frame) { frame.setPixels(pixels, 0, 256, 0, 0, 256, 240); }
        postInvalidate();
    }

    @Override protected void onSizeChanged(int w, int h, int ow, int oh) {
        float u = Math.min(w, h) / 100f;
        boolean tall = h > w;
        float sw = tall ? w : Math.min(w - 76 * u, h * 256f / 240f);
        float sh = sw * 240f / 256f;
        float top = tall ? 14 * u : (h - sh) / 2;
        screen.set((w - sw) / 2, top, (w + sw) / 2, top + sh);
        float cy = tall ? (screen.bottom + h) / 2 - 6 * u : h * 0.62f;
        dr = 18 * u; br = 9.5f * u;
        dx = 21 * u; dy = cy;
        ax = w - 12 * u; ay = cy - 7 * u;
        bx = w - 31 * u; by = cy + 7 * u;
        float sy = tall ? Math.min(h - 12 * u, cy + 30 * u) : h - 10 * u;
        float sx = tall ? w / 2f : 21 * u;
        select.set(sx - 19 * u, sy - 4 * u, sx - 2 * u, sy + 4 * u);
        if (tall) start.set(sx + 2 * u, sy - 4 * u, sx + 19 * u, sy + 4 * u);
        else start.set(w - 30 * u, sy - 4 * u, w - 13 * u, sy + 4 * u);
        menu.set(w - 14 * u, 2 * u, w - 2 * u, 12 * u);
    }

    @Override protected void onDraw(Canvas c) {
        c.drawColor(0xFF0D0B26);
        synchronized (frame) { c.drawBitmap(frame, null, screen, pixel); }
        float t = dr / 3;
        paint.setColor(0xCC3CBCFC);
        c.drawRect(dx - t, dy - dr, dx + t, dy + dr, paint);
        c.drawRect(dx - dr, dy - t, dx + dr, dy + t, paint);
        button(c, ax, ay, "A", 0xCCF83800);
        button(c, bx, by, "B", 0xCCF8B800);
        pill(c, select, "SELECT");
        pill(c, start, "START");
        pill(c, menu, "☰");
    }

    private void button(Canvas c, float x, float y, String s, int color) {
        paint.setColor(color);
        c.drawCircle(x, y, br, paint);
        label(c, s, x, y, br * 0.8f, 0xFF0D0B26);
    }

    private void pill(Canvas c, RectF r, String s) {
        paint.setColor(0xCC9878F8);
        c.drawRoundRect(r, r.height() / 2, r.height() / 2, paint);
        label(c, s, r.centerX(), r.centerY(), r.height() * 0.45f, 0xFF0D0B26);
    }

    private void label(Canvas c, String s, float x, float y, float size, int color) {
        paint.setColor(color);
        paint.setTextSize(size);
        paint.setTextAlign(Paint.Align.CENTER);
        c.drawText(s, x, y + size * 0.35f, paint);
    }

    @Override public boolean onTouchEvent(MotionEvent e) {
        int action = e.getActionMasked(), up = -1, bits = 0;
        if (action == MotionEvent.ACTION_DOWN && menu.contains(e.getX(), e.getY())) {
            onMenu.run();
            return true;
        }
        if (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_POINTER_UP) up = e.getActionIndex();
        if (action != MotionEvent.ACTION_CANCEL) {
            for (int i = 0; i < e.getPointerCount(); i++) {
                if (i == up) continue;
                float x = e.getX(i), y = e.getY(i);
                float px = x - dx, py = y - dy;
                if (Math.hypot(px, py) < dr * 1.35f) {       // диагонали тоже работают
                    if (px > dr * 0.3f) bits |= 1;
                    if (px < -dr * 0.3f) bits |= 2;
                    if (py > dr * 0.3f) bits |= 4;
                    if (py < -dr * 0.3f) bits |= 8;
                }
                if (Math.hypot(x - ax, y - ay) < br * 1.3f) bits |= 128;
                if (Math.hypot(x - bx, y - by) < br * 1.3f) bits |= 64;
                if (select.contains(x, y)) bits |= 32;
                if (start.contains(x, y)) bits |= 16;
            }
        }
        pad = bits;
        return true;
    }
}

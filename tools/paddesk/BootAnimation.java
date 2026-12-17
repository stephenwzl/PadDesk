// SPDX-License-Identifier: GPL-3.0-or-later
package dev.paddesk.app;

import android.graphics.Canvas;
import android.graphics.Paint;

final class BootAnimation {
    static final float INTRO = 0.45f, WIDTH = 48, TOP = -21, BOTTOM = 21;
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);

    void draw(Canvas canvas, float cx, float cy, float unit, float t) {
        canvas.save();
        canvas.translate(cx, cy);
        canvas.scale(unit, unit);
        paint.setColor(0xff87e1d4);
        paint.setAlpha(Math.min(255, Math.round(255 * t / INTRO)));
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(4);
        canvas.drawRoundRect(-22, -18, 22, 12, 4, 4, paint);
        canvas.drawLine(-12, 19, 12, 19, paint);
        canvas.restore();
    }
}

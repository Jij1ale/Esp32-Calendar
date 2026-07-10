package com.example.esp32calendar;

import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.RectF;
import android.graphics.drawable.Drawable;

public class RoundedBg extends Drawable {
    private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint stroke = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final int radius;

    public RoundedBg(int fillColor, int strokeColor, int radius) {
        this.radius = radius;
        fill.setColor(fillColor);
        fill.setStyle(Paint.Style.FILL);
        stroke.setColor(strokeColor);
        stroke.setStyle(Paint.Style.STROKE);
        stroke.setStrokeWidth(strokeColor == 0 ? 0 : 1.5f);
    }

    @Override
    public void draw(Canvas canvas) {
        RectF rect = new RectF(getBounds());
        rect.inset(1, 1);
        canvas.drawRoundRect(rect, radius, radius, fill);
        if (stroke.getStrokeWidth() > 0) {
            canvas.drawRoundRect(rect, radius, radius, stroke);
        }
    }

    @Override
    public void setAlpha(int alpha) {
        fill.setAlpha(alpha);
        stroke.setAlpha(alpha);
    }

    @Override
    public void setColorFilter(android.graphics.ColorFilter colorFilter) {
        fill.setColorFilter(colorFilter);
        stroke.setColorFilter(colorFilter);
    }

    @Override
    public int getOpacity() {
        return android.graphics.PixelFormat.TRANSLUCENT;
    }
}

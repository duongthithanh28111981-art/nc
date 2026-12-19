package com.ducthang.rootaim;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.view.View;

public class EspView extends View {
    private Paint boxPaint = new Paint();
    private Paint linePaint = new Paint();
    private Paint textPaint = new Paint();
    private int screenW, screenH;

    public EspView(Context context, int w, int h) {
        super(context);
        screenW = w;
        screenH = h;

        boxPaint.setColor(Color.RED);
        boxPaint.setStyle(Paint.Style.STROKE);
        boxPaint.setStrokeWidth(3);

        linePaint.setColor(Color.YELLOW);
        linePaint.setStrokeWidth(2);

        textPaint.setColor(Color.WHITE);
        textPaint.setTextSize(28);

        setWillNotDraw(false);
    }

    @Override
    protected void onDraw(Canvas canvas) {
        super.onDraw(canvas);

        float[] data = AimService.nativeGetEspData();
        if (data == null || data.length < 7) {
            postInvalidateDelayed(30);
            return;
        }

        float[] cam = AimService.nativeGetCamPos();
        if (cam == null || cam.length < 3) {
            postInvalidateDelayed(30);
            return;
        }

        float camX = cam[0], camY = cam[1], camZ = cam[2];
        int count = data.length / 7;

        for (int i = 0; i < count; i++) {
            float hx = data[i * 7];
            float hy = data[i * 7 + 1];
            float hz = data[i * 7 + 2];
            float dist = data[i * 7 + 6];

            float dx = hx - camX;
            float dy = hy - camY;
            float dz = hz - camZ;
            float len = (float) Math.sqrt(dx * dx + dy * dy + dz * dz);
            if (len < 0.1f) continue;

            float sx = screenW / 2f + (dx / len) * (screenW / 4f);
            float sy = screenH / 2f - (dy / len) * (screenH / 4f);
            float box = Math.max(30f, 1600f / len);

            canvas.drawRect(sx - box, sy - box, sx + box, sy + box, boxPaint);
            canvas.drawLine(screenW / 2f, screenH, sx, sy, linePaint);
            canvas.drawText(String.format("%.0fm", dist), sx - 20f, sy - box - 10f, textPaint);
        }

        postInvalidateDelayed(30);
    }
}

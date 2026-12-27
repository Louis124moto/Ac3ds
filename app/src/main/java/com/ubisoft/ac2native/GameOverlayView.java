package com.ubisoft.ac2native;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.RectF;
import android.view.MotionEvent;
import android.view.View;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

public class GameOverlayView extends View {
    public interface Listener {
        void onTouchButtonsChanged(long mask);
        void onTouchAxesChanged(float lx, float ly, float rx, float ry);
    }

    private static class Btn {
        String label;
        long mask;
        float cx, cy, r;
        boolean pressed;
        Btn(String l, long m) { label = l; mask = m; }
    }

    private static class Stick {
        float baseX, baseY, baseR;
        float knobX, knobY;
        float normX, normY;
        int pointerId = -1;
    }

    private final Listener listener;
    private final Paint pFill = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint pStroke = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint pText = new Paint(Paint.ANTI_ALIAS_FLAG);

    private final List<Btn> buttons = new ArrayList<>();
    private final Stick leftStick = new Stick();
    private final Stick rightStick = new Stick();
    private final Map<Integer, Btn> pointerBtns = new HashMap<>();

    private final RectF hudToggleRect = new RectF();
    private int hudMode = 0; // 0=normal, 1=dim, 2=hidden (toggle pill stays)
    private long lastMask = -1;

    public GameOverlayView(Context ctx, Listener l) {
        super(ctx);
        this.listener = l;

        pFill.setStyle(Paint.Style.FILL);
        pStroke.setStyle(Paint.Style.STROKE);
        pStroke.setStrokeWidth(3.5f);
        pText.setTextAlign(Paint.Align.CENTER);
        pText.setFakeBoldText(true);

        // Face buttons (right)
        buttons.add(new Btn("A", 1L << 0));
        buttons.add(new Btn("B", 1L << 1));
        buttons.add(new Btn("X", 1L << 2));
        buttons.add(new Btn("Y", 1L << 3));

        // Shoulders & Triggers
        buttons.add(new Btn("L",  1L << 6));
        buttons.add(new Btn("R",  1L << 7));
        buttons.add(new Btn("ZL", 1L << 8));
        buttons.add(new Btn("ZR", 1L << 9));

        // System (+ / - / L3 / R3)
        buttons.add(new Btn("+",  1L << 10));
        buttons.add(new Btn("-",  1L << 11));
        buttons.add(new Btn("L3", 1L << 4));
        buttons.add(new Btn("R3", 1L << 5));

        // D-Pad
        buttons.add(new Btn("<", 1L << 12));
        buttons.add(new Btn("^", 1L << 13));
        buttons.add(new Btn(">", 1L << 14));
        buttons.add(new Btn("v", 1L << 15));
    }

    private Btn findBtn(String label) {
        for (Btn b : buttons) if (b.label.equals(label)) return b;
        return null;
    }

    private void setBtnPos(String label, float x, float y, float r) {
        Btn b = findBtn(label);
        if (b != null) { b.cx = x; b.cy = y; b.r = r; }
    }

    @Override
    protected void onSizeChanged(int w, int h, int oldw, int oldh) {
        super.onSizeChanged(w, h, oldw, oldh);
        float u = Math.min(w / 16f, h / 9f);

        // Left & Right Analog Sticks
        leftStick.baseR = u * 1.45f;
        leftStick.baseX = u * 2.25f;
        leftStick.baseY = h - u * 2.15f;
        leftStick.knobX = leftStick.baseX;
        leftStick.knobY = leftStick.baseY;

        rightStick.baseR = u * 1.25f;
        rightStick.baseX = w - u * 5.10f;
        rightStick.baseY = h - u * 1.95f;
        rightStick.knobX = rightStick.baseX;
        rightStick.knobY = rightStick.baseY;

        // Face buttons diamond (bottom-right)
        float fx = w - u * 2.05f;
        float fy = h - u * 2.35f;
        float fd = u * 1.05f;
        float fr = u * 0.56f;
        setBtnPos("X", fx, fy - fd, fr);
        setBtnPos("B", fx, fy + fd, fr);
        setBtnPos("Y", fx - fd, fy, fr);
        setBtnPos("A", fx + fd, fy, fr);

        // D-Pad (mid-left above stick)
        float dx = u * 4.60f;
        float dy = h - u * 1.75f;
        float dd = u * 0.72f;
        float dr = u * 0.40f;
        setBtnPos("^", dx, dy - dd, dr);
        setBtnPos("v", dx, dy + dd, dr);
        setBtnPos("<", dx - dd, dy, dr);
        setBtnPos(">", dx + dd, dy, dr);

        // Shoulders (top-left & top-right)
        float sr = u * 0.62f;
        setBtnPos("ZL", u * 1.25f, u * 1.15f, sr);
        setBtnPos("L",  u * 2.75f, u * 1.15f, sr);
        setBtnPos("R",  w - u * 2.75f, u * 1.15f, sr);
        setBtnPos("ZR", w - u * 1.25f, u * 1.15f, sr);

        // Plus / Minus / L3 / R3
        float sysR = u * 0.44f;
        setBtnPos("-", w * 0.5f - u * 1.3f, u * 0.85f, sysR);
        setBtnPos("+", w * 0.5f + u * 1.3f, u * 0.85f, sysR);
        setBtnPos("L3", u * 1.15f, h - u * 4.10f, u * 0.38f);
        setBtnPos("R3", w - u * 1.15f, h - u * 4.40f, u * 0.38f);

        hudToggleRect.set(w * 0.5f - u * 0.65f, u * 0.45f, w * 0.5f + u * 0.65f, u * 1.15f);
        pText.setTextSize(u * 0.40f);
    }

    @Override
    protected void onDraw(Canvas c) {
        super.onDraw(c);

        // Always draw HUD toggle pill at top-center
        pFill.setColor(0x55000000);
        pStroke.setColor(0x88FFFFFF);
        c.drawRoundRect(hudToggleRect, 16f, 16f, pFill);
        c.drawRoundRect(hudToggleRect, 16f, 16f, pStroke);
        pText.setColor(0xCCFFFFFF);
        pText.setTextSize(hudToggleRect.height() * 0.45f);
        String hudLbl = (hudMode == 0) ? "HUD" : (hudMode == 1 ? "DIM" : "OFF");
        c.drawText(hudLbl, hudToggleRect.centerX(), hudToggleRect.centerY() + pText.getTextSize() * 0.35f, pText);

        if (hudMode == 2) return;
        int alphaFill = (hudMode == 0) ? 75 : 30;
        int alphaStroke = (hudMode == 0) ? 145 : 65;
        int alphaText = (hudMode == 0) ? 210 : 100;

        // Draw Sticks
        drawStick(c, leftStick, alphaFill, alphaStroke);
        drawStick(c, rightStick, alphaFill, alphaStroke);

        // Draw Buttons
        for (Btn b : buttons) {
            int f = b.pressed ? 160 : alphaFill;
            pFill.setColor(b.pressed ? Color.argb(f, 50, 190, 170) : Color.argb(f, 20, 20, 20));
            pStroke.setColor(Color.argb(alphaStroke, 255, 255, 255));
            c.drawCircle(b.cx, b.cy, b.r, pFill);
            c.drawCircle(b.cx, b.cy, b.r, pStroke);
            pText.setColor(Color.argb(alphaText, 255, 255, 255));
            pText.setTextSize(b.r * 0.72f);
            c.drawText(b.label, b.cx, b.cy + pText.getTextSize() * 0.35f, pText);
        }
    }

    private void drawStick(Canvas c, Stick s, int af, int as) {
        pFill.setColor(Color.argb(af / 2, 15, 15, 15));
        pStroke.setColor(Color.argb(as, 255, 255, 255));
        c.drawCircle(s.baseX, s.baseY, s.baseR, pFill);
        c.drawCircle(s.baseX, s.baseY, s.baseR, pStroke);
        pFill.setColor(Color.argb(af + 45, 220, 220, 220));
        c.drawCircle(s.knobX, s.knobY, s.baseR * 0.40f, pFill);
    }

    private void updateStick(Stick s, float x, float y) {
        float dx = x - s.baseX;
        float dy = y - s.baseY;
        float dist = (float) Math.hypot(dx, dy);
        float maxR = s.baseR;
        if (dist > maxR && dist > 0f) {
            dx = dx * (maxR / dist);
            dy = dy * (maxR / dist);
        }
        s.knobX = s.baseX + dx;
        s.knobY = s.baseY + dy;
        s.normX = dx / maxR;
        s.normY = -dy / maxR; // Screen Y down -> Switch +Y up
    }

    private void resetStick(Stick s) {
        s.pointerId = -1;
        s.knobX = s.baseX;
        s.knobY = s.baseY;
        s.normX = 0f;
        s.normY = 0f;
    }

    private void dispatchState() {
        long mask = 0;
        for (Btn b : buttons) b.pressed = false;
        for (Btn b : pointerBtns.values()) {
            b.pressed = true;
            mask |= b.mask;
        }
        if (mask != lastMask) {
            lastMask = mask;
            listener.onTouchButtonsChanged(mask);
        }
        listener.onTouchAxesChanged(leftStick.normX, leftStick.normY, rightStick.normX, rightStick.normY);
    }

    @Override
    public boolean onTouchEvent(MotionEvent ev) {
        int action = ev.getActionMasked();
        int idx = ev.getActionIndex();
        int pid = ev.getPointerId(idx);

        if (action == MotionEvent.ACTION_DOWN || action == MotionEvent.ACTION_POINTER_DOWN) {
            float x = ev.getX(idx);
            float y = ev.getY(idx);
            if (hudToggleRect.contains(x, y)) {
                hudMode = (hudMode + 1) % 3;
                invalidate();
                return true;
            }
            if (hudMode == 2) return false;

            // Check buttons first (within 1.18x hit radius)
            Btn hit = null;
            float bestD = Float.MAX_VALUE;
            for (Btn b : buttons) {
                float d = (float) Math.hypot(x - b.cx, y - b.cy);
                if (d <= b.r * 1.18f && d < bestD) { bestD = d; hit = b; }
            }
            if (hit != null) {
                pointerBtns.put(pid, hit);
            } else if (leftStick.pointerId == -1 && Math.hypot(x - leftStick.baseX, y - leftStick.baseY) <= leftStick.baseR * 1.45f) {
                leftStick.pointerId = pid;
                updateStick(leftStick, x, y);
            } else if (rightStick.pointerId == -1 && Math.hypot(x - rightStick.baseX, y - rightStick.baseY) <= rightStick.baseR * 1.45f) {
                rightStick.pointerId = pid;
                updateStick(rightStick, x, y);
            }
            dispatchState();
            invalidate();
            return true;
        } else if (action == MotionEvent.ACTION_MOVE) {
            int cnt = ev.getPointerCount();
            for (int i = 0; i < cnt; i++) {
                int p = ev.getPointerId(i);
                float x = ev.getX(i), y = ev.getY(i);
                if (p == leftStick.pointerId) updateStick(leftStick, x, y);
                else if (p == rightStick.pointerId) updateStick(rightStick, x, y);
            }
            dispatchState();
            invalidate();
            return true;
        } else if (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_POINTER_UP || action == MotionEvent.ACTION_CANCEL) {
            if (action == MotionEvent.ACTION_CANCEL) {
                pointerBtns.clear();
                resetStick(leftStick);
                resetStick(rightStick);
            } else {
                pointerBtns.remove(pid);
                if (pid == leftStick.pointerId) resetStick(leftStick);
                if (pid == rightStick.pointerId) resetStick(rightStick);
            }
            dispatchState();
            invalidate();
            return true;
        }
        return super.onTouchEvent(ev);
    }
}

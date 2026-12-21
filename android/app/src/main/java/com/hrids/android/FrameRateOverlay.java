package com.hrids.android;

import android.content.Context;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.widget.TextView;

/**
 * One lightweight UI refresh per second, independent of the diagnostic panel.
 * 一排「NN 帧 · X.X GB · 电池 36.5℃ · 发热 正常」（#528 第 15 项第二片 / #2993）：帧数与内存每秒读一次，
 * 电池温度和系统热状态档跟在后面；同一排显示，不再折成两行。
 */
final class FrameRateOverlay extends TextView {
    private final Handler handler = new Handler(Looper.getMainLooper());
    private final FrameRateSample sample = new FrameRateSample();
    private final PssSampler memory = PssSampler.forSelf(NativeBridge::guestBackingBytes);
    private final String format, thermalFormat;
    private final String[] thermalLevels;
    private final android.os.PowerManager power;
    private boolean resumed, enabled;
    private final Runnable tick = new Runnable() {
        @Override public void run() {
            if (!resumed || !enabled) return;
            double fps = sample.sample(NativeBridge.gamePresentCount(), SystemClock.elapsedRealtimeNanos());
            setText(line(fps));
            handler.postDelayed(this, 1000);
        }
    };

    /** 一排：帧数 / 内存 / 电池温度 / 发热档，用同一个间隔符连起来。 */
    private String line(double fps) {
        return PerfBrief.line(format, fps, memory.latestKb()) + " · " + thermal();
    }

    FrameRateOverlay(Context context) {
        super(context);
        format = context.getString(R.string.fps_overlay_brief);
        thermalFormat = context.getString(R.string.fps_overlay_thermal);
        thermalLevels = context.getResources().getStringArray(R.array.thermal_levels);
        power = context.getSystemService(android.os.PowerManager.class);
        setTextColor(0xFFFFFFFF);
        setTextSize(14);
        setTypeface(android.graphics.Typeface.MONOSPACE);
        setBackgroundColor(0xB0000000);
        int pad = Math.round(6 * getResources().getDisplayMetrics().density);
        setPadding(pad * 2, pad, pad * 2, pad);
        setClickable(false);
        setFocusable(false);
        setContentDescription(context.getString(R.string.fps_overlay_description));
        setVisibility(GONE);
    }

    void setEnabledForGame(boolean value) {
        enabled = value;
        setVisibility(value ? VISIBLE : GONE);
        refresh();
    }

    void setResumed(boolean value) { resumed = value; refresh(); }

    /** 第二行：电池温度（粘性广播，registerReceiver(null, …) 只取当前值、不登记接收器）与系统热状态档；读不到的一段显示「—」。 */
    private String thermal() {
        int tenths = PerfBrief.TEMP_NONE, status = -1;
        try {
            android.content.Intent battery = getContext().registerReceiver(null,
                new android.content.IntentFilter(android.content.Intent.ACTION_BATTERY_CHANGED));
            if (battery != null && battery.hasExtra(android.os.BatteryManager.EXTRA_TEMPERATURE))
                tenths = battery.getIntExtra(android.os.BatteryManager.EXTRA_TEMPERATURE, PerfBrief.TEMP_NONE);
        } catch (RuntimeException ignored) { }
        try {
            if (power != null) status = power.getCurrentThermalStatus();
        } catch (RuntimeException ignored) { }
        return PerfBrief.thermalLine(thermalFormat, thermalLevels, tenths, status);
    }

    /** 偏好 display/fps_pos 对应的停靠方位（PerfBrief.position）。 */
    static int gravity(int pos) {
        switch (PerfBrief.position(pos)) {
            case PerfBrief.POS_TOP_START: return android.view.Gravity.TOP | android.view.Gravity.START;
            case PerfBrief.POS_TOP_END: return android.view.Gravity.TOP | android.view.Gravity.END;
            case PerfBrief.POS_BOTTOM_START: return android.view.Gravity.BOTTOM | android.view.Gravity.START;
            case PerfBrief.POS_BOTTOM_END: return android.view.Gravity.BOTTOM | android.view.Gravity.END;
            default: return android.view.Gravity.TOP | android.view.Gravity.CENTER_HORIZONTAL;
        }
    }

    private void refresh() {
        handler.removeCallbacks(tick);
        sample.reset();
        setText(line(Double.NaN));
        if (enabled && resumed) { memory.start(); handler.post(tick); }
        else memory.stop();
    }
}

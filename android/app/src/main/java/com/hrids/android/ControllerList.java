package com.hrids.android;

import android.app.Activity;
import android.app.AlertDialog;
import android.view.InputDevice;

import java.util.ArrayList;
import java.util.List;

/**
 * 游戏库右上的手柄钮（同 iOS CoverFlowView 的 ControllerChip）：数字是已连接的手柄数，点开列出它们的名字。
 * 口径同 MainActivity.gamepadConnected（PadFeedback.isGamepad：只认真有手柄按键的设备），界面层直接读系统输入设备表。
 */
final class ControllerList {
    private ControllerList() { }

    /** 已连接手柄的名字，按系统设备表的顺序。 */
    static List<String> names() {
        List<String> names = new ArrayList<>();
        for (int id : InputDevice.getDeviceIds()) {
            InputDevice device = InputDevice.getDevice(id);
            if (PadFeedback.isGamepad(device)) names.add(device.getName());
        }
        return names;
    }

    /** 点手柄钮：列出已连接的手柄；一个都没有就说「未连接手柄」（同 iOS 手柄页的空状态）。 */
    static void show(Activity activity) {
        List<String> names = names();
        new AlertDialog.Builder(activity)
            .setTitle(R.string.controllers_title)
            .setMessage(names.isEmpty() ? activity.getString(R.string.controllers_none) : String.join("\n", names))
            .setPositiveButton(android.R.string.ok, null)
            .show();
    }
}

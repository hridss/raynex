// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
package org.s2arm.android;

import java.io.File;

/**
 * 玩家指定的「游戏目录」把 SAF 树 URI 折算成真实路径用的纯函数（没有安卓类型，宿主 JDK 单测直接跑）。
 *
 * 只认系统「文件」选择器里本机存储 / SD 卡的目录（externalstorage 文档提供方）：
 * <ul>
 * <li>{@code primary:Games/MyGames} → 主存储根 / Games/MyGames；</li>
 * <li>{@code 1A2B-3C4D:Games} → /storage/1A2B-3C4D/Games；</li>
 * <li>其它提供方（下载、云盘等）或 {@code home:} / {@code downloads:} 卷：认不出，回 null，界面让玩家换一个目录。</li>
 * </ul>
 * 解析结果只允许落在卷根以内（拒绝 {@code ..}）；是否真的可读由调用方再看。
 */
final class GameDirPath {
    private GameDirPath() { }

    /** 文档 ID → 路径；认不出 / 越界回 null。primary / storage 是卷根（主存储、/storage）。 */
    static File resolve(String docId, File primaryRoot, File storageRoot) {
        if (docId == null || primaryRoot == null || storageRoot == null) return null;
        int colon = docId.indexOf(':');
        if (colon <= 0) return null;
        String volume = docId.substring(0, colon), relative = docId.substring(colon + 1);
        File root;
        if ("primary".equals(volume)) root = primaryRoot;
        else if ("home".equals(volume) || "downloads".equals(volume)) return null;   // 逻辑目录，不对应卷根
        else if (!volume.isEmpty() && volume.indexOf('/') < 0 && volume.indexOf('\\') < 0) root = new File(storageRoot, volume);
        else return null;
        if (relative.isEmpty()) return root;
        File resolved = new File(root, relative);
        try {
            String base = root.getCanonicalPath() + File.separator, path = resolved.getCanonicalPath();
            return path.equals(root.getCanonicalPath()) || path.startsWith(base) ? resolved : null;
        } catch (java.io.IOException broken) {
            return null;
        }
    }

    /** 目录名：文档 ID 最后一段（{@code primary:Games/MyGames} → {@code MyGames}）；根目录用卷名。 */
    static String name(String docId) {
        if (docId == null) return "";
        int colon = docId.indexOf(':');
        String relative = colon < 0 ? docId : docId.substring(colon + 1);
        int slash = relative.lastIndexOf('/');
        String tail = slash < 0 ? relative : relative.substring(slash + 1);
        if (!tail.isEmpty()) return tail;
        return colon < 0 ? docId : docId.substring(0, colon);
    }
}

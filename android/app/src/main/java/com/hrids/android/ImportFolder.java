package com.hrids.android;

import java.io.File;
import java.util.Locale;

/**
 * 游戏库界面看「放这里导入」文件夹（TwoFileImport.DROP）用的几件事：给玩家看的位置、文件名里的游戏名、
 * 「用 Raynex 打开」落进去的文件名。没有安卓类型，宿主 JDK 单测直接跑（ImportFolderTest）。
 */
final class ImportFolder {
    private ImportFolder() { }

    /** 给玩家看的位置：在手机存储根下就写相对路径（Android/media/&lt;包名&gt;/放这里导入），media 拿不到就按包名写约定位置。 */
    static String shown(File media, File storageRoot, String packageName) {
        if (media == null) return "Android/media/" + packageName + "/" + TwoFileImport.DROP;
        String drop = TwoFileImport.dropDir(media).getPath(), root = storageRoot == null ? null : storageRoot.getPath() + "/";
        return root != null && drop.startsWith(root) ? drop.substring(root.length()) : drop;
    }

    /** 「&lt;名字&gt;.s2arm」「&lt;名字&gt;.img」→「&lt;名字&gt;」（不分大小写）；别的扩展名原样返回。 */
    static String gameName(String file) {
        String lower = file.toLowerCase(Locale.ROOT);
        for (String ext : new String[] {".s2arm", ".img"})
            if (lower.endsWith(ext) && lower.length() > ext.length()) return file.substring(0, file.length() - ext.length());
        return file;
    }

    /** 用 Raynex 打开时落进导入文件夹的文件名：与 TwoFileImport.receive 同一条规则（ImportFolderTest 拿 receive 的真结果比对）。 */
    static String openedFile(String displayName) {
        String name = displayName == null ? "" : new File(displayName).getName().replace('\u0000', '_');
        if (name.isEmpty() || name.startsWith(".")) name = "opened" + name;
        if (!name.toLowerCase(Locale.ROOT).endsWith(".s2arm")) name += ".s2arm";
        return name;
    }
}

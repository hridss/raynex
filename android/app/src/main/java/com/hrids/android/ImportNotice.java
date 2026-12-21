package com.hrids.android;

import android.content.Context;

/**
 * 两件套导入（TwoFileImport.Result）每个结果码给玩家的一句话：发生了什么 + 下一步。
 * 不显示码、不显示 detail（原生给的原因只进日志，GameLibrary 已记）；名字取文件名去掉扩展名（.s2arm / .img 就叫游戏名）。
 */
final class ImportNotice {
    private ImportNotice() { }

    static String text(Context context, TwoFileImport.Result result) {
        String name = ImportFolder.gameName(result.file);
        switch (result.code) {
            case TwoFileImport.Code.OK: return context.getString(R.string.library_installed, name);
            case TwoFileImport.Code.MISSING_IMG: return context.getString(R.string.import_missing_img, name, TwoFileImport.DROP);
            case TwoFileImport.Code.MISSING_S2ARM: return context.getString(R.string.import_missing_s2arm, name, TwoFileImport.DROP);
            case TwoFileImport.Code.PAIR_MISMATCH: return context.getString(R.string.import_pair_mismatch, name);
            case TwoFileImport.Code.VERSION_MISMATCH: return context.getString(R.string.import_version_mismatch, name);
            case TwoFileImport.Code.FORMAT_UNSUPPORTED: return context.getString(R.string.import_format_unsupported, name);
            case TwoFileImport.Code.ABI_MISMATCH: return context.getString(R.string.import_abi_mismatch, name);
            case TwoFileImport.Code.APP_TOO_OLD: return context.getString(R.string.import_app_too_old, name);
            case TwoFileImport.Code.PACK_TOO_OLD: return context.getString(R.string.import_pack_too_old, name);
            case TwoFileImport.Code.NO_SPACE: return result.needBytes > 0   // 还差多少（原生估的，0 = 不知道）
                ? context.getString(R.string.import_no_space_need, name, GameMods.size(result.needBytes))
                : context.getString(R.string.import_no_space, name);
            case TwoFileImport.Code.BAD_FILE: return context.getString(R.string.import_bad_file, name);
            case TwoFileImport.Code.GAME_RUNNING: return context.getString(R.string.import_game_running, name);
            default: return context.getString(R.string.import_failed_other, name);   // 以后新加的码：不露码，给通用的下一步
        }
    }

    /** 缺另一半：提示旁边给「怎么拷进来」。 */
    static boolean missingHalf(String code) {
        return TwoFileImport.Code.MISSING_IMG.equals(code) || TwoFileImport.Code.MISSING_S2ARM.equals(code);
    }
}

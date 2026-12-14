// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
package org.s2arm.android;

/**
 * 社区补丁文案：iOS 的键（ios/l10n 的 cpatch.*，CommunityPatches 里用的就是这些键）→ 安卓资源（点换下划线、小驼峰换下划线）。
 * 逐条写出来、不按名字反查资源；宿主单测 CommunityPatchesTest 核三件事：CommunityPatches 用到的键都在 KEYS 里、
 * 每个键对上同名资源、中英文案逐字等于 iOS。
 */
final class CommunityPatchStrings {
    private CommunityPatchStrings() {}

    static final String[] KEYS = {
        "cpatch.title",
        "cpatch.notice",
        "cpatch.footer",
        "cpatch.group.widescreen",
        "cpatch.group.fps",
        "cpatch.group.gfx",
        "cpatch.item.detail",
        "cpatch.license.none",
        "cpatch.tag.verified",
        "cpatch.tag.unverified",
        "cpatch.title.splitScreen",
        "cpatch.title.swapInterval",
        "cpatch.title.enabler",
        "cpatch.title.inGame",
        "cpatch.title.fps",
        "cpatch.title.resolution",
        "cpatch.title.docked",
        "cpatch.title.handheld",
        "cpatch.title.dofRemove",
        "cpatch.title.dofImprove",
        "cpatch.title.dofTweak",
        "cpatch.title.noDynamicRes",
        "cpatch.title.noResScaling",
        "cpatch.title.lodBias",
        "cpatch.title.noMotionBlur",
        "cpatch.title.noOutlines",
        "cpatch.title.shadowRes",
        "cpatch.title.noCutsceneFx",
        "cpatch.title.ratio",
        "cpatch.title.ultrawide",
        "cpatch.title.graphics",
        "cpatch.title.widescreenPatch",
        "cpatch.title.fpsPatch",
        "cpatch.title.gfxPatch",
        "cpatch.title.autoRatio",
        "cpatch.title.adaptive"
    };

    /** 键 → 资源号；不认的键回 0。 */
    static int id(String key) {
        return switch (key) {
            case "cpatch.title" -> R.string.cpatch_title;
            case "cpatch.notice" -> R.string.cpatch_notice;
            case "cpatch.footer" -> R.string.cpatch_footer;
            case "cpatch.group.widescreen" -> R.string.cpatch_group_widescreen;
            case "cpatch.group.fps" -> R.string.cpatch_group_fps;
            case "cpatch.group.gfx" -> R.string.cpatch_group_gfx;
            case "cpatch.item.detail" -> R.string.cpatch_item_detail;
            case "cpatch.license.none" -> R.string.cpatch_license_none;
            case "cpatch.tag.verified" -> R.string.cpatch_tag_verified;
            case "cpatch.tag.unverified" -> R.string.cpatch_tag_unverified;
            case "cpatch.title.splitScreen" -> R.string.cpatch_title_split_screen;
            case "cpatch.title.swapInterval" -> R.string.cpatch_title_swap_interval;
            case "cpatch.title.enabler" -> R.string.cpatch_title_enabler;
            case "cpatch.title.inGame" -> R.string.cpatch_title_in_game;
            case "cpatch.title.fps" -> R.string.cpatch_title_fps;
            case "cpatch.title.resolution" -> R.string.cpatch_title_resolution;
            case "cpatch.title.docked" -> R.string.cpatch_title_docked;
            case "cpatch.title.handheld" -> R.string.cpatch_title_handheld;
            case "cpatch.title.dofRemove" -> R.string.cpatch_title_dof_remove;
            case "cpatch.title.dofImprove" -> R.string.cpatch_title_dof_improve;
            case "cpatch.title.dofTweak" -> R.string.cpatch_title_dof_tweak;
            case "cpatch.title.noDynamicRes" -> R.string.cpatch_title_no_dynamic_res;
            case "cpatch.title.noResScaling" -> R.string.cpatch_title_no_res_scaling;
            case "cpatch.title.lodBias" -> R.string.cpatch_title_lod_bias;
            case "cpatch.title.noMotionBlur" -> R.string.cpatch_title_no_motion_blur;
            case "cpatch.title.noOutlines" -> R.string.cpatch_title_no_outlines;
            case "cpatch.title.shadowRes" -> R.string.cpatch_title_shadow_res;
            case "cpatch.title.noCutsceneFx" -> R.string.cpatch_title_no_cutscene_fx;
            case "cpatch.title.ratio" -> R.string.cpatch_title_ratio;
            case "cpatch.title.ultrawide" -> R.string.cpatch_title_ultrawide;
            case "cpatch.title.graphics" -> R.string.cpatch_title_graphics;
            case "cpatch.title.widescreenPatch" -> R.string.cpatch_title_widescreen_patch;
            case "cpatch.title.fpsPatch" -> R.string.cpatch_title_fps_patch;
            case "cpatch.title.gfxPatch" -> R.string.cpatch_title_gfx_patch;
            case "cpatch.title.autoRatio" -> R.string.cpatch_title_auto_ratio;
            case "cpatch.title.adaptive" -> R.string.cpatch_title_adaptive;
            default -> 0;
        };
    }
}

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// 《旷野之息》1.9.0（Switch）专用站点表：只属于社区 Mod 源树（mods/botw_coop），不进通用宿主。
// 完整构建身份、段界、偏移、期望字见 docs/旷野之息联机/06-模块边界与适配层.md。
#ifndef S2A_BOTW_COOP_SITES_H
#define S2A_BOTW_COOP_SITES_H

#define BOTW_PROGRAM_ID "01007EF00011E000"
#define BOTW_GAME_VERSION "1.9.0"
#define BOTW_BUILD_ID "cd57b23fa4bbad65803d9788c01821ee"

#define BOTW_VFR_OFF 0x151d494ull    // VFR::updateInterval 入口（1.9.0，真机实测）
#define BOTW_VFR_ORIG 0xB9407A68u    // ldr w8, [x19, #0x78]
#define BOTW_PINFO_OFF 0x1e13ed0ull  // PlayerInfo（1.9.0）
#define BOTW_POS_OFF 0x88ull         // PlayerInfo + 0x88：三个 float 的世界坐标
#define BOTW_TRAMP_OFF 0x4000000ull  // 主程序基址之后的固定偏移（模块合计约 53 MB）；与 VFR 的距离 < 128 MB，B 够得着
#define BOTW_TRAMP_SIZE 0x1000ull
#define A_TRAMP_SCRATCH 0x4100000ull  // 替身参数临时页（mmap 到 main+0x4100000）
#define A_CURRENT_AS 0x14a0040ull     // 当前 AS 查询目标（06 表；首字无参考真值，只核可读）
#define A_ACTOR_TYPE 0x56b6d0ull      // Actor::getActorType 类调用（期望字见 s2a_botw_sites_verify）
#define A_BYML_GET_U32 0x128d5b8ull
#define A_EQUIP_GET 0x56d8d8ull
#define A_HANDLE_RELEASE 0x1126464ull // 首字无参考真值，只核可读
#define A_SAFESTRING_VT 0x1bc32c8ull  // 数据槽（vtable 指针）
#define A_STR_HASHID 0x1626a71ull     // 字符串 "HashId"
#define A_PAUSE_STATE 0x1e1611cull    // 游戏暂停态 u32
// W7 背包：pouch 管理器槽与游戏原生加物品（参考 world.inc / weaponbonus.inc；首字无参考真值，只核可读）
#define A_POUCH_MGR 0x1e18570ull
#define A_POUCH_ADD 0xe81250ull       // f(SafeString *, count)
#define A_POUCH_REMOVE1 0xd93320ull   // f(pouch mgr, SafeString *) 首字无参考真值
// W3 树木：取 LumberjackTree AI / 砍倒（参考 trees.inc；首字无参考真值，只核可读）
#define A_TREE_AI 0x951a50ull
#define A_TREE_FELL 0x95157cull
#define TREE_AI_VT 0x1c71338ull
#define TREE_AI_FELL 0x24cull
#define TREE_AI_DIR 0x2b8ull
#define TREE_AI_INSTANT 0x2dcull
// 其余由 adapter 使用、进 manifest/sites_verify 的 1.9.0 站点（首字无公开参考真值，只核可读；数据槽核对 8 字节可读）
#define A_BONE_MTX 0x152f0d4ull
#define A_AS_RES_CTX 0x14a4d3cull
#define A_STOP_AS 0x149f1f0ull
#define A_AS_SYNC_LAYER 0x14a21dcull
#define A_AS_SET_FRAME 0x14a2424ull
#define A_AS_SET_FRAME_ARG 0x1d66e68ull
#define A_XLINK_EVENT 0x159f00cull
#define A_FX_KILL 0x56d010ull
#define A_MAPICON_MGR 0x1e17ef8ull
#define A_SCREEN_MGR 0x1e374b8ull
#define A_APP_MAP_VT 0x1ce8298ull
// 1.9.0 AppMap 布局、世界碰撞与同区旅行。见参考 mapmark / footik / tpbuddy。
#define A_MAP_PANE 0xf6f800ull
#define A_RAY_CTOR 0x1306b24ull
#define A_RAY_LAYERS_WORLD 0x12164b0ull
#define A_RAY_SET_SEG 0x13054d0ull
#define A_RAY_CAST 0x1306b80ull
#define A_RAY_HIT_POS 0x13060b4ull
#define A_RAY_DTOR 0x1305278ull
#define A_WARP_EVENT 0xe81a30ull
#define A_MAP_TYPE 0x1dae3a0ull
#define A_MAP_NAME 0x1dae3d8ull
#define A_RB_SET_TRANSFORM 0x12d3d24ull
#define ACTOR_LIFE_VF 0x2b8ull  // actor vtable 槽：生命值地址（对象/树通用，参考 objects.inc）

// P2：替身 actor（参考 SavageWind-Coop runtime/coop.c 的调用序列；地址是 1.9.0 的主程序内偏移）
#define A_CREATE_NOW 0x1535900ull
#define A_PARAMS_INIT 0x112615cull
#define A_PARAMS_ADD 0x1126168ull
#define A_CREATOR_SLOT 0x1d66550ull
#define A_HEAPS_SLOT 0x1d66558ull
#define A_PARAMS_VT_SLOT 0x1d664b0ull
#define A_SAFESTRING_VT_SLOT 0x1d66260ull
#define A_KEY_POS 0x1632442ull
#define A_MATERIAL_GROUPS 0x126ba4cull
#define A_MATERIAL_GROUPS_ARG 0x1d66c98ull
#define ACTOR_MODEL 0x4e0ull
#define A_DELETE_ACTOR 0x1514bacull   // f(actor, reason)：从 actor 管理器摘除并跑析构（参考 coop.c）
#define A_PLAY_AS 0x149f250ull   // f(as, SafeString *name, slot, layer, morph; s0=s1=-1)
#define ACTOR_AS 0x560ull
// W3 火：化学组件（actor vtable +0x308）状态与游戏原生点燃 / 熄灭调用（参考 fire.inc，guest 地址 − MAIN_BASE）
#define ACTOR_CHEM_VFUNC 0x308ull
#define A_FIRE_IGNITE 0x10f1ab4ull  // 首字无参考真值：只核对可读（调用后验证）
#define A_FIRE_EXTINGUISH 0x10f1f44ull  // 首字无参考真值：只核对可读（调用后验证）
// W6 命中开关 / 火把：输出信号位（actor+0x71c bit0）与游戏原生 setEmittingOutputSignal(actor, bit, on)
#define ACTOR_OUT_SIGNALS 0x71cull
#define A_EVENT_MGR 0x1e3a638ull     // 事件管理器指针槽（数据槽；活动事件在 mgr+0x1d2b8）
// W6 过场启动（参考 story.inc event_start_args；地址换算 = guest 地址 − 0x7000000000）：
//   EventMeta ctor(meta) / names(meta, flow, entry, empty) / dtor(meta)，参数 str(op, value, &name) / bool(op, value_ptr, &name)，
//   提交 call(mgr, req)；req{0x30=0x101 矩阵, 0x38=meta, 0x48=actor}。首字无参考真值，只核可读（调用后验证）。
#define A_EVT_META_CTOR 0x1112508ull
#define A_EVT_META_NAMES 0x1112794ull
#define A_EVT_META_DTOR 0x11128b4ull
#define A_EVT_CALL 0x110d590ull
#define A_EVT_PARAM_STR 0x11134d0ull
#define A_EVT_PARAM_BOOL 0x11138f8ull
#define A_EMPTY_STR 0x15e615bull     // 空 cstring（数据）
// W2 GONE 未加载对象写世界旗标（参考 world.inc / gate.inc：GameDataMgr 槽 + setBool 内部调用；首字无参考真值，只核可读）
#define A_GDT_MGR 0x1e3b188ull
#define A_GDT_SET_BOOL 0xbc162cull    // f(mgr+0xbb0, bool, SafeString*, 1, 1) → x0 bit0
#define A_SET_OUT_SIGNAL 0x15335d8ull  // 首字无参考真值：只核对可读（调用后验证）
// W6 地板压板（SWITCH）：刚体 setLinearVelocity(eps in s0) / setFixed
#define A_RB_SET_LINVEL 0x12d3210ull  // 首字无参考真值：只核对可读（调用后验证）
#define A_RB_SET_FIXED 0x12d316cull  // 首字无参考真值：只核对可读（调用后验证）
// W5/F4 元素箭原生玩家状态（参考 elemarrow.inc）：
#define ELEMARROW_STATUS 0x2550ull
#define ELEMARROW_STATUS_VT 0x1cd76e0ull
#define A_ELEMARROW_START 0xcc41f4ull  // 首字无参考真值：只核对可读（调用后验证）
#define A_ELEMARROW_DAMAGE 0xb8ebd4ull
#define ELEMARROW_FIRST 2
#define ELEMARROW_DAMAGE_MUL 0x28ull  // 状态结构内伤害倍率（≤2 个 float；无参考真值，真机运行时校验：读到 0 即不写并记日志）
#define ELEMARROW_KINDS 3

#endif

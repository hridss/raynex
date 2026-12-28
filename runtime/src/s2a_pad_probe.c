// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include "s2a_pad_probe.h"

#include <string.h>

#include "s2a_pad.h"

static s2a_face_probe g_probe = {.step = S2A_FACE_PROBE_DONE, .edge_key = {-1, -1, -1, -1}};

int s2a_face_probe_order(int out[4]) {
    if (!out) return 0;
    for (int i = 0; i < 4; i++) out[i] = -1;
    for (int e = 0; e < 4; e++) if (g_probe.edge_key[e] < 0 || g_probe.edge_key[e] > 3) return 0;
    unsigned seen = 0;
    for (int e = 0; e < 4; e++) seen |= 1u << g_probe.edge_key[e];
    if (seen != 15) return 0;
    // 任天堂位序 A 在东侧（右）、B 在南、X 在北、Y 在西：out[i] = 第 i 位该读的键
    static const int edge_of_position[4] = {S2A_FACE_PROBE_RIGHT, S2A_FACE_PROBE_BOTTOM, S2A_FACE_PROBE_TOP, S2A_FACE_PROBE_LEFT};
    for (int i = 0; i < 4; i++) out[i] = g_probe.edge_key[edge_of_position[i]];
    return 1;
}

static void finish(void) {
    int o[4];
    if (s2a_face_probe_order(o)) {
        s2a_pad_face_order_set(o);
        g_probe.step = S2A_FACE_PROBE_DONE;
        g_probe.on = 0;
    } else {
        s2a_face_probe_cancel();
    }
}

int s2a_face_probe_step(uint64_t now_ns, const int *pressed, int n) {
    if (!g_probe.on || g_probe.step >= S2A_FACE_PROBE_DONE) return 0;
    if (!pressed || n <= 0) { g_probe.last_release_ns = 0; return 0; }   // 全部松开：下一次按下可以马上接
    if (n != 1) return 0;   // 同时按两颗：这次不算，等松开重按
    int key = pressed[0];
    if (key < 0 || key > 3) return 0;
    if (g_probe.last_release_ns && now_ns - g_probe.last_release_ns < 150ull * 1000000ull) return 0;   // 同一次按压的余波
    int step = g_probe.step;
    g_probe.last_release_ns = now_ns;   // 按住不放：下一拍还在按，不再推进（松开时清零）
    for (int e = 0; e < step; e++) if (g_probe.edge_key[e] == key) { s2a_face_probe_cancel(); return 1; }   // 同一颗键占两格：量乱了
    g_probe.edge_key[step] = key;
    g_probe.step = step + 1;
    if (g_probe.step >= S2A_FACE_PROBE_DONE) { finish(); return 1; }
    return 1;
}

void s2a_face_probe_begin(void) {
    memset(&g_probe, 0, sizeof g_probe);
    g_probe.on = 1;
    for (int i = 0; i < 4; i++) g_probe.edge_key[i] = -1;
}

void s2a_face_probe_cancel(void) {
    memset(&g_probe, 0, sizeof g_probe);
    g_probe.step = S2A_FACE_PROBE_DONE;
    for (int i = 0; i < 4; i++) g_probe.edge_key[i] = -1;
    s2a_pad_face_order_set(NULL);   // 退回 v2：按类型 + 布局
}

int s2a_face_probe_state(int *step, int edge_key[4]) {
    if (!g_probe.on) return 0;
    if (step) *step = g_probe.step;
    if (edge_key) memcpy(edge_key, g_probe.edge_key, sizeof g_probe.edge_key);
    return 1;
}

// 启动器写的 face-probe.json：{"schema":1,"on":true,"step":2,"edges":[1,0,-1,-1]}。
//   只认这么一小份文本：键名 → 值，逗号分隔；不用 JSON 库（宿主原生层不引）
static int field_int(const char *json, const char *key, int *out) {
    if (!json || !key || !out) return 0;
    const char *p = strstr(json, key);
    if (!p) return 0;
    p += strlen(key);
    while (*p == ' ' || *p == ':' || *p == '"' || *p == '\t') p++;
    if (*p == 't' || *p == 'f') { *out = *p == 't'; return 1; }   // 布尔（Swift 的 JSONEncoder 写的是 true / false）
    int neg = 0;
    if (*p == '-') { neg = 1; p++; }
    if (*p < '0' || *p > '9') return 0;
    int v = 0;
    while (*p >= '0' && *p <= '9') v = v * 10 + (*p++ - '0');
    *out = neg ? -v : v;
    return 1;
}

int s2a_face_probe_load(uint64_t now_ms, const char *json) {
    int on = 0, step = S2A_FACE_PROBE_DONE;
    if (!field_int(json, "\"on\"", &on) || !on) { s2a_pad_face_order_set(NULL); return 0; }
    (void)now_ms;
    if (!field_int(json, "\"step\"", &step) || step < 0 || step > S2A_FACE_PROBE_DONE) {
        s2a_face_probe_cancel();
        return 0;
    }
    s2a_face_probe_begin();
    g_probe.step = step;
    // 读到的这一拍现在就算「按着」，否则同一拍里紧跟着的采样会把刚读到的键当成第一次按下
    g_probe.last_release_ns = now_ms ? now_ms * 1000000ull : 1;   // 0 回来会被当成「已松开」；现在的钟一定不为 0，退回 1 ns 也只会挡掉同一拍
    if (step == 0) return 1;
    const char *p = strstr(json, "\"edges\"");
    int e = 0;
    if (p) {
        p = strchr(p, '[');
        if (p) {
            p++;
            while (e < 4 && *p) {
            while (*p == ' ' || *p == ',' || *p == '\t') p++;
            int neg = 0;
            if (*p == '-') { neg = 1; p++; }
            if (*p >= '0' && *p <= '9') {
                int v = 0;
                while (*p >= '0' && *p <= '9') v = v * 10 + (*p++ - '0');
                g_probe.edge_key[e++] = neg ? -v : v;
            } else if (*p == ']') break;
            else { while (e < 4) g_probe.edge_key[e++] = -1; break; }   // 读不懂的尾巴：没读到的按没读到算
        }
        }
    }
    if (step >= S2A_FACE_PROBE_DONE) finish();
    return 1;
}

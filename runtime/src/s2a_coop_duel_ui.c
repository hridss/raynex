// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include "s2a_coop_duel_ui.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static int clamp_ms(uint64_t v) { return v > 0x7fffffffull ? 0x7fffffff : (int)v; }

void s2a_coop_duel_ui_from(const s2a_duel *d, uint64_t now_ms, int latency_ms, uint32_t rules_gen,
                           s2a_coop_duel_ui_state *out) {
    if (!out) return;
    memset(out, 0, sizeof *out);
    out->mode = S2A_DUEL_UI_MODE_DUEL;
    out->rules_gen = rules_gen;
    out->rules_ready = rules_gen != 0;
    out->latency_ms = latency_ms;
    if (!d) return;
    out->match_id = d->match_id;
    out->ready[0] = d->ready[0];
    out->ready[1] = d->ready[1];
    out->round_no = d->round_no;
    out->max_rounds = d->cfg.max_rounds;
    out->wins_needed = d->cfg.wins_needed;
    out->score[0] = d->wins[0];
    out->score[1] = d->wins[1];
    out->hp[0] = d->hp[0];
    out->hp[1] = d->hp[1];
    out->result = d->match_result;
    out->aborted_reason = d->aborted_reason;

    out->phase = s2a_duel_wire_phase(d->phase);
    if (d->paused && (d->phase == S2A_DUEL_FIGHT || d->phase == S2A_DUEL_COUNTDOWN)) {
        out->phase = 4;
        out->pause_reason = (d->disconnected[0] || d->disconnected[1]) ? 1 : 2;
    }

    uint64_t now_ns = now_ms * 1000000ull;
    if (d->phase == S2A_DUEL_COUNTDOWN && !d->paused && now_ns > d->phase_ns) {
        uint64_t elapsed = (now_ns - d->phase_ns) / 1000000ull;
        out->countdown_ms = elapsed >= (uint64_t)d->cfg.countdown_ms ? 0 : d->cfg.countdown_ms - clamp_ms(elapsed);
    }
    if (d->phase == S2A_DUEL_FIGHT) {
        int elapsed = s2a_duel_fight_elapsed_ms(d, now_ns);
        out->remain_ms = elapsed >= d->cfg.round_ms ? 0 : d->cfg.round_ms - elapsed;
    }
    if (out->pause_reason && now_ns > d->pause_start_ns) {
        uint64_t paused = (now_ns - d->pause_start_ns) / 1000000ull;
        if (out->pause_reason == 1) {
            out->reconnect_ms =
                paused >= (uint64_t)d->cfg.reconnect_grace_ms ? 0 : d->cfg.reconnect_grace_ms - clamp_ms(paused);
        }
    }
}

static size_t put_line(char *out, size_t cap, size_t o, const char *s) {
    if (!out || cap == 0) return 0;
    while (*s && o + 1 < cap) out[o++] = *s++;
    out[o] = 0;
    return o;
}

static size_t put_fmt(char *out, size_t cap, size_t o, const char *fmt, ...) {
    if (!out || cap == 0) return 0;
    if (o + 1 >= cap) return o;
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (n < 0) return o;
    return put_line(out, cap, o, buf);
}

static const char *phase_name(int p) {
    switch (p) {
    case 0: return "大厅";
    case 1: return "准备";
    case 2: return "倒计时";
    case 3: return "比赛";
    case 4: return "暂停";
    case 5: return "结算";
    case 6: return "结束";
    default: return "未知";
    }
}

size_t s2a_coop_duel_ui_format(const s2a_coop_duel_ui_state *s, char *out, size_t cap) {
    if (!out || cap == 0 || !s) return 0;
    out[0] = 0;
    size_t o = 0;
    o = put_fmt(out, cap, o, "模式：%s\n", s->mode == S2A_DUEL_UI_MODE_DUEL ? "双人决斗" : "未知");
    if (s->rules_ready) o = put_fmt(out, cap, o, "规则：第 %u 版\n", (unsigned)s->rules_gen);
    else o = put_line(out, cap, o, "规则：等待房主设置\n");
    if (s->latency_ms < 0) o = put_line(out, cap, o, "延迟：未测\n");
    else o = put_fmt(out, cap, o, "延迟：%d ms\n", s->latency_ms);
    o = put_fmt(out, cap, o, "准备：主%s 客%s\n", s->ready[0] ? "已准备" : "未准备", s->ready[1] ? "已准备" : "未准备");
    o = put_fmt(out, cap, o, "阶段：%s\n", phase_name(s->phase));
    if (s->phase == 2 || s->countdown_ms > 0)
        o = put_fmt(out, cap, o, "倒计时：%.1f s\n", (double)s->countdown_ms / 1000.0);
    if (s->phase == 3 || s->remain_ms > 0) o = put_fmt(out, cap, o, "剩余：%.1f s\n", (double)s->remain_ms / 1000.0);
    o = put_fmt(out, cap, o, "比分：主 %d : %d 客（第 %d/%d 局，先赢 %d 局）\n", s->score[0], s->score[1], s->round_no,
                s->max_rounds, s->wins_needed);
    o = put_fmt(out, cap, o, "生命：主 %d / 客 %d\n", s->hp[0], s->hp[1]);
    if (s->pause_reason == 1) o = put_fmt(out, cap, o, "暂停原因：失联（重连倒计时 %.1f s）\n", (double)s->reconnect_ms / 1000.0);
    else if (s->pause_reason == 2) o = put_line(out, cap, o, "暂停原因：主动暂停\n");
    if (s->result == 1) o = put_line(out, cap, o, "结果：主胜\n");
    else if (s->result == 2) o = put_line(out, cap, o, "结果：客胜\n");
    else if (s->result == 3) o = put_line(out, cap, o, "结果：平\n");
    if (s->aborted_reason == 1) o = put_line(out, cap, o, "中止：失联超时\n");
    else if (s->aborted_reason == 2) o = put_line(out, cap, o, "中止：主动中止\n");
    return o;
}

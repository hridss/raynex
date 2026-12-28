// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include "s2a_coop_duel_proto.h"

#include <math.h>
#include <string.h>

static void put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (8 * i)); }
static void put64(uint8_t *p, uint64_t v) { for (int i = 0; i < 8; i++) p[i] = (uint8_t)(v >> (8 * i)); }
static uint16_t get16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t get32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint64_t get64(const uint8_t *p) {
    uint64_t v = 0;
    for (int i = 0; i < 8; i++) v |= (uint64_t)p[i] << (8 * i);
    return v;
}
static void putf(uint8_t *p, float f) { uint32_t u; memcpy(&u, &f, 4); put32(p, u); }
static float getf(const uint8_t *p) { uint32_t u = get32(p); float f; memcpy(&f, &u, 4); return f; }

uint8_t s2a_coop_duel_payload_size(uint8_t type) {
    switch (type) {
    case S2A_DUEL_MSG_HELLO: return 8;
    case S2A_DUEL_MSG_RULES: return 24;
    case S2A_DUEL_MSG_READY: return 9;
    case S2A_DUEL_MSG_START: return 36;
    case S2A_DUEL_MSG_POSE: return 66;
    case S2A_DUEL_MSG_CONTACT: return 16;
    case S2A_DUEL_MSG_SCORE: return 12;
    case S2A_DUEL_MSG_END: return 12;
    case S2A_DUEL_MSG_ACK: return 9;
    case S2A_DUEL_MSG_RESYNC: return 8;
    case S2A_DUEL_MSG_ABORT: return 6;
    case S2A_DUEL_MSG_CLOCK: return 28;
    default: return 0;
    }
}

int s2a_coop_duel_ack_allowed(uint8_t acked_type) {
    return acked_type == S2A_DUEL_MSG_START || acked_type == S2A_DUEL_MSG_SCORE || acked_type == S2A_DUEL_MSG_END;
}

int s2a_coop_duel_hello_common(uint8_t min_a, uint8_t max_a, uint16_t caps_a, uint8_t min_b, uint8_t max_b,
                               uint16_t caps_b) {
    uint16_t need = S2A_DUEL_HELLO_CAP_TRAJ | S2A_DUEL_HELLO_CAP_RELIABLE;
    if ((caps_a & need) != need || (caps_b & need) != need) return 0;
    if (min_a > max_a || min_b > max_b || min_a > max_b || min_b > max_a) return 0;
    int v = max_a < max_b ? max_a : max_b;
    return v >= 1 ? v : 0;
}

static void pack_payload(uint8_t type, const s2a_duel_msg *m, uint8_t *p) {
    switch (type) {
    case S2A_DUEL_MSG_HELLO:
        p[0] = m->hello_min, p[1] = m->hello_max;
        put16(p + 2, m->caps);
        put32(p + 4, m->manifest);
        break;
    case S2A_DUEL_MSG_RULES:
        put32(p, m->rules_gen);
        put32(p + 4, m->area);
        put16(p + 8, m->venue);
        put16(p + 10, m->equip_set);
        put16(p + 12, m->hp);
        put16(p + 14, m->dmg);
        put16(p + 16, m->time_limit_s);
        p[18] = m->countdown_s, p[19] = m->wins_needed, p[20] = m->max_rounds, p[21] = m->tick_hz;
        put16(p + 22, m->window_ms);
        break;
    case S2A_DUEL_MSG_READY:
        put32(p, m->rules_gen);
        put32(p + 4, m->ready_gen);
        p[8] = m->ready;
        break;
    case S2A_DUEL_MSG_START:
        put32(p, m->ready_gen);
        put32(p + 4, m->start_tick);
        put32(p + 8, m->deadline_tick);
        for (int s = 0; s < 2; s++)
            for (int k = 0; k < 3; k++) putf(p + 12 + s * 12 + k * 4, m->spawn[s][k]);
        break;
    case S2A_DUEL_MSG_POSE:
        put32(p, m->sample_seq);
        put32(p + 4, m->ext_instance);
        put32(p + 8, m->area);
        put16(p + 12, m->equip_set);
        put16(p + 14, m->anim);
        put16(p + 16, m->flags);
        for (int k = 0; k < 3; k++) putf(p + 18 + k * 4, m->foot[k]);
        for (int k = 0; k < 3; k++) putf(p + 30 + k * 4, m->root[k]);
        for (int k = 0; k < 3; k++) putf(p + 42 + k * 4, m->tip[k]);
        for (int k = 0; k < 3; k++) putf(p + 54 + k * 4, m->facing[k]);
        break;
    case S2A_DUEL_MSG_CONTACT:
        put32(p, m->verdict_id);
        put32(p + 4, m->instance);
        p[8] = m->attacker, p[9] = m->target, p[10] = m->verdict, p[11] = 0;
        put16(p + 12, m->hp_before);
        put16(p + 14, m->hp_after);
        break;
    case S2A_DUEL_MSG_SCORE:
        put16(p, m->hp_now[0]);
        put16(p + 2, m->hp_now[1]);
        p[4] = m->wins[0], p[5] = m->wins[1], p[6] = m->phase, p[7] = 0;
        put32(p + 8, m->remain_tick);
        break;
    case S2A_DUEL_MSG_END:
        put32(p, m->result_id);
        p[4] = m->winner, p[5] = m->reason, p[6] = m->wins[0], p[7] = m->wins[1];
        put16(p + 8, m->hp_now[0]);
        put16(p + 10, m->hp_now[1]);
        break;
    case S2A_DUEL_MSG_ACK:
        p[0] = m->ack_type;
        put32(p + 1, m->ack_seq);
        put32(p + 5, m->applied_rev);
        break;
    case S2A_DUEL_MSG_RESYNC:
        put32(p, m->last_rev);
        put32(p + 4, m->resync_result_id);
        break;
    case S2A_DUEL_MSG_ABORT:
        p[0] = m->reason, p[1] = m->abort_scope;
        put32(p + 2, m->known_rev);
        break;
    case S2A_DUEL_MSG_CLOCK:
        put32(p, m->clock_req);
        put64(p + 4, m->t1);
        put64(p + 12, m->t2);
        put64(p + 20, m->t3);
        break;
    default: break;
    }
}

static int finite3(const float v[3]) { return isfinite(v[0]) && isfinite(v[1]) && isfinite(v[2]); }

static int unpack_payload(uint8_t type, const uint8_t *p, uint16_t n, s2a_duel_msg *m) {
    if (n != s2a_coop_duel_payload_size(type)) return 0;
    memset(m, 0, sizeof *m);
    switch (type) {
    case S2A_DUEL_MSG_HELLO:
        m->hello_min = p[0], m->hello_max = p[1];
        m->caps = get16(p + 2);
        m->manifest = get32(p + 4);
        return m->hello_min >= 1 && m->hello_max >= m->hello_min;
    case S2A_DUEL_MSG_RULES:
        m->rules_gen = get32(p);
        m->area = get32(p + 4);
        m->venue = get16(p + 8);
        m->equip_set = get16(p + 10);
        m->hp = get16(p + 12);
        m->dmg = get16(p + 14);
        m->time_limit_s = get16(p + 16);
        m->countdown_s = p[18], m->wins_needed = p[19], m->max_rounds = p[20], m->tick_hz = p[21];
        m->window_ms = get16(p + 22);
        return m->rules_gen != 0 && m->venue != 0 && m->equip_set != 0 && m->hp >= 1 && m->hp <= 1000 &&
               m->dmg <= 1000 && m->time_limit_s >= 1 && m->time_limit_s <= 3600 && m->countdown_s <= 60 &&
               m->wins_needed >= 1 && m->max_rounds >= m->wins_needed && m->max_rounds <= 15 && m->tick_hz >= 1 &&
               m->tick_hz <= 240 && m->window_ms <= 2000;
    case S2A_DUEL_MSG_READY:
        m->rules_gen = get32(p);
        m->ready_gen = get32(p + 4);
        m->ready = p[8];
        return m->ready <= 1;
    case S2A_DUEL_MSG_START:
        m->ready_gen = get32(p);
        m->start_tick = get32(p + 4);
        m->deadline_tick = get32(p + 8);
        for (int s = 0; s < 2; s++)
            for (int k = 0; k < 3; k++) m->spawn[s][k] = getf(p + 12 + s * 12 + k * 4);
        return m->ready_gen != 0 && m->deadline_tick > m->start_tick && finite3(m->spawn[0]) && finite3(m->spawn[1]);
    case S2A_DUEL_MSG_POSE:
        m->sample_seq = get32(p);
        m->ext_instance = get32(p + 4);
        m->area = get32(p + 8);
        m->equip_set = get16(p + 12);
        m->anim = get16(p + 14);
        m->flags = get16(p + 16);
        for (int k = 0; k < 3; k++) m->foot[k] = getf(p + 18 + k * 4);
        for (int k = 0; k < 3; k++) m->root[k] = getf(p + 30 + k * 4);
        for (int k = 0; k < 3; k++) m->tip[k] = getf(p + 42 + k * 4);
        for (int k = 0; k < 3; k++) m->facing[k] = getf(p + 54 + k * 4);
        return m->area != 0 && m->equip_set != 0 && m->anim <= 1 && (m->flags & ~7u) == 0 && finite3(m->foot) &&
               finite3(m->root) && finite3(m->tip) && finite3(m->facing);
    case S2A_DUEL_MSG_CONTACT:
        m->verdict_id = get32(p);
        m->instance = get32(p + 4);
        m->attacker = p[8], m->target = p[9], m->verdict = p[10];
        m->hp_before = get16(p + 12);
        m->hp_after = get16(p + 14);
        return p[11] == 0 && m->attacker <= 1 && m->target <= 1 && m->attacker != m->target && m->verdict <= 2 &&
               m->hp_before <= 1000 && m->hp_after <= m->hp_before;
    case S2A_DUEL_MSG_SCORE:
        m->hp_now[0] = get16(p);
        m->hp_now[1] = get16(p + 2);
        m->wins[0] = p[4], m->wins[1] = p[5], m->phase = p[6];
        m->remain_tick = get32(p + 8);
        return p[7] == 0 && m->phase <= 6 && m->hp_now[0] <= 1000 && m->hp_now[1] <= 1000 && m->wins[0] <= 15 &&
               m->wins[1] <= 15;
    case S2A_DUEL_MSG_END:
        m->result_id = get32(p);
        m->winner = p[4], m->reason = p[5], m->wins[0] = p[6], m->wins[1] = p[7];
        m->hp_now[0] = get16(p + 8);
        m->hp_now[1] = get16(p + 10);
        return m->winner <= 2 && m->reason <= 6 && m->wins[0] <= 15 && m->wins[1] <= 15 && m->hp_now[0] <= 1000 &&
               m->hp_now[1] <= 1000;
    case S2A_DUEL_MSG_ACK:
        m->ack_type = p[0];
        m->ack_seq = get32(p + 1);
        m->applied_rev = get32(p + 5);
        return m->ack_type >= 1 && m->ack_type <= 12;
    case S2A_DUEL_MSG_RESYNC:
        m->last_rev = get32(p);
        m->resync_result_id = get32(p + 4);
        return 1;
    case S2A_DUEL_MSG_ABORT:
        m->reason = p[0], m->abort_scope = p[1];
        m->known_rev = get32(p + 2);
        return m->reason <= 6 && m->abort_scope <= 1;
    case S2A_DUEL_MSG_CLOCK:
        m->clock_req = get32(p);
        m->t1 = get64(p + 4);
        m->t2 = get64(p + 12);
        m->t3 = get64(p + 20);
        return 1;
    default:
        return 0;
    }
}

int s2a_coop_duel_pack(uint8_t type, const s2a_duel_hdr *h, const s2a_duel_msg *m, uint8_t *out, size_t cap) {
    uint8_t psz = s2a_coop_duel_payload_size(type);
    if (!h || !m || !out || !psz || cap < S2A_DUEL_HDR_SIZE + psz) return 0;
    if (h->seat > 1) return 0;
    size_t len = S2A_DUEL_HDR_SIZE + psz;
    memset(out, 0, len);
    out[0] = 'R', out[1] = 'X', out[2] = 'D', out[3] = '1';
    out[4] = S2A_DUEL_VERSION;
    out[5] = type;
    put16(out + 6, psz);
    put64(out + 8, h->room_gen);
    put64(out + 16, h->match_id);
    put16(out + 24, h->round_no);
    out[26] = h->seat;
    out[27] = 0;
    put32(out + 28, h->seq);
    put32(out + 32, h->tick);
    put32(out + 36, h->revision);
    pack_payload(type, m, out + S2A_DUEL_HDR_SIZE);
    return (int)len;
}

int s2a_coop_duel_unpack(const uint8_t *buf, size_t len, s2a_duel_frame *out, s2a_duel_msg *m) {
    if (!buf || !out || !m || len < S2A_DUEL_HDR_SIZE) return 0;
    if (buf[0] != 'R' || buf[1] != 'X' || buf[2] != 'D' || buf[3] != '1') return 0;
    if (buf[4] != S2A_DUEL_VERSION) return 0;
    uint8_t type = buf[5];
    uint8_t psz = s2a_coop_duel_payload_size(type);
    if (!psz) return 0;
    if (get16(buf + 6) != psz || len != S2A_DUEL_HDR_SIZE + psz) return 0;
    if (buf[27] != 0) return 0;
    uint8_t seat = buf[26];
    if (seat > 1) return 0;
    if (!unpack_payload(type, buf + S2A_DUEL_HDR_SIZE, psz, m)) return 0;
    memset(out, 0, sizeof *out);
    out->h.room_gen = get64(buf + 8);
    out->h.match_id = get64(buf + 16);
    out->h.round_no = get16(buf + 24);
    out->h.seat = seat;
    out->h.type = type;
    out->h.seq = get32(buf + 28);
    out->h.tick = get32(buf + 32);
    out->h.revision = get32(buf + 36);
    out->payload_len = psz;
    memcpy(out->payload, buf + S2A_DUEL_HDR_SIZE, psz);
    return 1;
}

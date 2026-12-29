// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include "s2a_coop_event.h"

#include <string.h>

size_t s2a_coop_event_build(const s2a_coop_key *key, const s2a_coop_event_packet *p, uint8_t *out) {
    if (!key || !p || !out || p->count > S2A_COOP_EVENTS_PER_PACKET) return 0;
    memset(out, 0, S2A_COOP_EVENT_WIRE);
    uint32_t magic = S2A_COOP_EVENT_MAGIC;
    memcpy(out + 0, &magic, 4);
    out[4] = (uint8_t)S2A_COOP_VERSION;
    out[5] = p->count;
    memcpy(out + 8, &p->ack, 4);
    memcpy(out + 16, &p->session, 8);
    memcpy(out + 24, &p->echo, 8);
    memcpy(out + 32, p->e, sizeof p->e);
    uint64_t tag = s2a_coop_siphash24(key->k0, key->k1, out, S2A_COOP_EVENT_SIZE);
    for (int i = 0; i < 8; i++) out[S2A_COOP_EVENT_SIZE + (size_t)i] = (uint8_t)(tag >> (8 * i));
    return S2A_COOP_EVENT_WIRE;
}

int s2a_coop_event_parse(const s2a_coop_key *key, const uint8_t *packet, size_t len, s2a_coop_event_packet *out) {
    if (!key || !packet || len != S2A_COOP_EVENT_WIRE) return 0;
    s2a_coop_event_packet p;
    memcpy(&p, packet, S2A_COOP_EVENT_SIZE);
    if (p.magic != S2A_COOP_EVENT_MAGIC || p.version != S2A_COOP_VERSION || p.count > S2A_COOP_EVENTS_PER_PACKET) return 0;
    uint64_t tag = 0;
    for (int i = 7; i >= 0; i--) tag = tag << 8 | packet[S2A_COOP_EVENT_SIZE + (size_t)i];
    if (tag != s2a_coop_siphash24(key->k0, key->k1, packet, S2A_COOP_EVENT_SIZE)) return 0;
    if (out) *out = p;
    return 1;
}

void s2a_coop_event_link_reset(s2a_coop_event_link *l) {
    if (!l) return;
    memset(l, 0, sizeof *l);
    l->out_next_id = 1;
}

int s2a_coop_event_push(s2a_coop_event_link *l, uint16_t type, const void *data, int len) {
    if (!l || len < 0 || len > (int)S2A_COOP_EVENT_DATA) return 0;
    if (l->out_count >= (int)S2A_COOP_EVENT_QUEUE) return 0;
    if (l->out_next_id == 0) l->out_next_id = 1;
    s2a_coop_event_item *e = &l->out[l->out_count++];
    memset(e, 0, sizeof *e);
    e->id = l->out_next_id++;
    e->type = type;
    e->len = (uint16_t)len;
    if (len > 0 && data) memcpy(e->data, data, (size_t)len);
    return 1;
}

int s2a_coop_event_prepare(s2a_coop_event_link *l, s2a_coop_event_packet *p, uint64_t session, uint64_t echo, uint64_t now_ns) {
    if (!l || !p) return 0;
    memset(p, 0, sizeof *p);
    p->magic = S2A_COOP_EVENT_MAGIC;
    p->version = (uint8_t)S2A_COOP_VERSION;
    p->ack = l->in_last;
    p->session = session;
    p->echo = echo;
    p->count = (uint8_t)(l->out_count < (int)S2A_COOP_EVENTS_PER_PACKET ? l->out_count : (int)S2A_COOP_EVENTS_PER_PACKET);
    if (p->count) memcpy(p->e, l->out, sizeof p->e[0] * p->count);
    return p->count > 0 || (l->ack_until_ns && now_ns < l->ack_until_ns);
}

int s2a_coop_event_receive(s2a_coop_event_link *l, const s2a_coop_event_packet *p, uint64_t now_ns,
                           s2a_coop_event_accept accept, void *ctx) {
    if (!l || !p || p->magic != S2A_COOP_EVENT_MAGIC || p->count > S2A_COOP_EVENTS_PER_PACKET) return 0;
    int drop = 0;
    while (drop < l->out_count && (int32_t)(p->ack - l->out[drop].id) >= 0) drop++;
    if (drop) {
        memmove(l->out, l->out + drop, sizeof l->out[0] * (size_t)(l->out_count - drop));
        l->out_count -= drop;
    }
    int taken = 0;
    for (int i = 0; i < (int)p->count; i++) {
        const s2a_coop_event_item *e = &p->e[i];
        if (e->id != l->in_last + 1 || e->len > S2A_COOP_EVENT_DATA) continue;
        if (!accept || !accept(e, ctx)) break;
        l->in_last = e->id;
        taken++;
    }
    if (p->count) l->ack_until_ns = now_ns + S2A_COOP_EVENT_ACK_NS;
    return taken;
}

typedef struct {
    s2a_coop_event_item *out;
    int remaining;
} event_buffer;

static int copy_event(const s2a_coop_event_item *item, void *ctx) {
    event_buffer *buf = ctx;
    if (buf->remaining <= 0) return 0;
    if (buf->out) *buf->out++ = *item;
    buf->remaining--;
    return 1;
}

int s2a_coop_event_take(s2a_coop_event_link *l, const s2a_coop_event_packet *p, uint64_t now_ns,
                        s2a_coop_event_item *out, int cap) {
    event_buffer buf = {out, cap};
    return s2a_coop_event_receive(l, p, now_ns, copy_event, &buf);
}

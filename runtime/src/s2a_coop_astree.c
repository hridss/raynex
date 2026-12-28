// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// SWCA 动作树数据报、索引表和校验；布局与 SavageWind-Coop runtime/coop_net.h / runtime/coop/astree.inc 对齐。
#include "s2a_coop_astree.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const uint8_t s2a_coop_astree_float_kinds[S2A_COOP_ASIN_FLOATS] = {0, 1, 2, 3, 4, 6, 7, 8, 9, 10, 11, 12, 15, 16, 17, 23, 24, 25, 26, 28};
const uint8_t s2a_coop_astree_str_kinds[S2A_COOP_ASIN_STRS] = {44, 45, 47, 48, 49, 54, 57, 58, 59, 60, 61};

static const char *g_names[S2A_COOP_AS_NAME_COUNT];
static const char *g_strings[S2A_COOP_AS_STRING_COUNT];
static int g_ready;
static char g_data[16384];

static uint64_t get64(const uint8_t *p) {
    uint64_t v = 0;
    for (int i = 7; i >= 0; i--) v = v << 8 | p[i];
    return v;
}

int s2a_coop_astree_ok(const s2a_coop_as_tree *t) {
    if (!t || (t->flags & ~(S2A_COOP_ASTREE_VALID | S2A_COOP_ASTREE_FX)) || t->charge_lv > 2) return 0;
    unsigned n = (t->champ & 0x30u) >> 4;
    if (!(t->flags & S2A_COOP_ASTREE_VALID)) {
        if (t->champ) return 0;
    } else if ((t->champ & 0x2u) ? n < 1 : n != 0) {
        return 0;
    }
    if (t->eat > S2A_COOP_EAT_MAX || (t->fx_mask >> S2A_COOP_FX_PROPS) ||
        (!(t->flags & S2A_COOP_ASTREE_FX) && t->fx_mask)) return 0;
    for (unsigned i = 0; i < S2A_COOP_FX_PROPS; i++) {
        union { uint32_t u; float f; int32_t i; } v;
        v.u = t->fx[i];
        if (!((isfinite(v.f) && fabsf(v.f) <= 1000000.0f) || (v.i >= -100000 && v.i <= 100000))) return 0;
        if (!((t->fx_mask >> i) & 1u) && t->fx[i]) return 0;
    }
    for (unsigned i = 0; i < S2A_COOP_ASIN_FLOATS; i++)
        if (!isfinite(t->f[i]) || fabsf(t->f[i]) > 100000.0f) return 0;
    for (int i = 0; i < 3; i++)
        if (!isfinite(t->normal[i]) || fabsf(t->normal[i]) > 2.0f || !isfinite(t->vel[i]) || fabsf(t->vel[i]) > 20.0f) return 0;
    if (t->charge < -1000 || t->charge > 1000 || t->combo < -1000 || t->combo > 1000) return 0;
    for (unsigned i = 0; i < S2A_COOP_ASIN_STRS; i++)
        if (t->str[i] >= S2A_COOP_AS_STRING_COUNT) return 0;
    for (unsigned i = 0; i < S2A_COOP_ASTREE_N; i++)
        if (t->as[i] >= S2A_COOP_AS_NAME_COUNT) return 0;
    return 1;
}

size_t s2a_coop_astree_build(const s2a_coop_key *key, const s2a_coop_as_tree_packet *p, uint8_t *out) {
    if (!key || !p || !out) return 0;
    memset(out, 0, S2A_COOP_ASTREE_WIRE);
    uint32_t magic = S2A_COOP_ASTREE_MAGIC;
    memcpy(out + 0, &magic, 4);
    out[4] = (uint8_t)S2A_COOP_VERSION;
    out[5] = p->origin;
    memcpy(out + 8, &p->seq, 4);
    memcpy(out + 16, &p->session, 8);
    memcpy(out + 24, &p->echo, 8);
    memcpy(out + 32, &p->t, sizeof p->t);
    uint64_t tag = s2a_coop_siphash24(key->k0, key->k1, out, S2A_COOP_ASTREE_SIZE);
    for (int i = 0; i < 8; i++) out[S2A_COOP_ASTREE_SIZE + i] = (uint8_t)(tag >> (8 * i));
    return S2A_COOP_ASTREE_WIRE;
}

int s2a_coop_astree_parse(const s2a_coop_key *key, const uint8_t *packet, size_t len, s2a_coop_as_tree_packet *out) {
    if (!key || !packet || len != S2A_COOP_ASTREE_WIRE) return 0;
    uint32_t magic;
    memcpy(&magic, packet, 4);
    if (magic != S2A_COOP_ASTREE_MAGIC || packet[4] != S2A_COOP_VERSION) return 0;
    if (get64(packet + S2A_COOP_ASTREE_SIZE) != s2a_coop_siphash24(key->k0, key->k1, packet, S2A_COOP_ASTREE_SIZE)) return 0;
    s2a_coop_as_tree_packet p;
    memset(&p, 0, sizeof p);
    p.magic = magic;
    p.version = packet[4];
    p.origin = packet[5];
    memcpy(&p.seq, packet + 8, 4);
    memcpy(&p.session, packet + 16, 8);
    memcpy(&p.echo, packet + 24, 8);
    memcpy(&p.t, packet + 32, sizeof p.t);
    if (!s2a_coop_astree_ok(&p.t)) return 0;
    if (out) *out = p;
    return 1;
}

static uint32_t crc32_buf(const unsigned char *d, size_t n) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; i++) {
        crc ^= d[i];
        for (int k = 0; k < 8; k++) crc = (crc & 1u) ? (crc >> 1) ^ 0xEDB88320u : crc >> 1;
    }
    return ~crc;
}

int s2a_coop_astree_load_text(char *buf, size_t n, int verify_crc) {
    static const char header[] = "SWASTREE1\n";
    if (!buf || n < sizeof header - 1 || memcmp(buf, header, sizeof header - 1)) return 0;
    if (verify_crc && crc32_buf((const unsigned char *)buf, n) != 0x465885fau) return 0;
    char *p = buf + sizeof header - 1, *end = buf + n;
    for (unsigned i = 0; i < S2A_COOP_AS_NAME_COUNT + S2A_COOP_AS_STRING_COUNT; i++) {
        char *nl = memchr(p, '\n', (size_t)(end - p));
        if (!nl) return 0;
        *nl = 0;
        if (i < S2A_COOP_AS_NAME_COUNT) g_names[i] = p;
        else g_strings[i - S2A_COOP_AS_NAME_COUNT] = p;
        p = nl + 1;
    }
    if (p != end) return 0;
    g_ready = 1;
    return 1;
}

int s2a_coop_astree_load_file(const char *path) {
    if (!path || !*path) return 0;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    size_t n = fread(g_data, 1, sizeof g_data - 1, f);
    int complete = feof(f) && !ferror(f);
    fclose(f);
    if (!complete) return 0;
    g_data[n] = 0;
    g_ready = 0;
    return s2a_coop_astree_load_text(g_data, n, 1);
}

int s2a_coop_astree_load_default(void) {
    if (g_ready) return 1;
    char path[1200];
    const char *v = getenv("S2A_COOP_ASTREE");
    if (v && *v && s2a_coop_astree_load_file(v)) return 1;
    const char *ov = getenv("S2A_ROMFS_OVERLAY");
    if (ov && *ov && snprintf(path, sizeof path, "%s/coop_astree.dat", ov) < (int)sizeof path && s2a_coop_astree_load_file(path)) return 1;
    const char *gd = getenv("S2A_GAME_DATA");
    if (gd && *gd && snprintf(path, sizeof path, "%s/ui_overlay/romfs/coop_astree.dat", gd) < (int)sizeof path &&
        s2a_coop_astree_load_file(path)) return 1;
    return 0;
}

int s2a_coop_astree_ready(void) { return g_ready; }
const char *s2a_coop_astree_name(int idx) { return idx > 0 && (unsigned)idx < S2A_COOP_AS_NAME_COUNT ? g_names[idx] : ""; }
const char *s2a_coop_astree_string(int idx) { return idx > 0 && (unsigned)idx < S2A_COOP_AS_STRING_COUNT ? g_strings[idx] : ""; }
int s2a_coop_astree_index_name(const char *s) {
    if (!s || !*s) return 0;
    for (unsigned i = 1; i < S2A_COOP_AS_NAME_COUNT; i++) if (g_names[i] && !strcmp(s, g_names[i])) return (int)i;
    return 0;
}
int s2a_coop_astree_index_string(const char *s) {
    if (!s || !*s) return 0;
    for (unsigned i = 1; i < S2A_COOP_AS_STRING_COUNT; i++) if (g_strings[i] && !strcmp(s, g_strings[i])) return (int)i;
    return 0;
}

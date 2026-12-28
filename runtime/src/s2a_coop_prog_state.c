// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include "s2a_coop_prog_state.h"

#include <string.h>

void s2a_coop_prog_state_init(s2a_coop_prog_state *s, uint32_t gen) {
    if (!s) return;
    memset(s, 0, sizeof *s);
    s->gen = gen;
}

void s2a_coop_prog_state_generation(s2a_coop_prog_state *s, uint32_t gen) {
    if (!s || s->gen == gen) return;
    memset(s, 0, sizeof *s);
    s->gen = gen;
}

int s2a_coop_prog_state_has(const s2a_coop_prog_state *s, const char *key) {
    if (!s || !key || !key[0]) return 0;
    for (int i = 0; i < s->n; i++)
        if (!strcmp(s->key[i], key)) return 1;
    return 0;
}

int s2a_coop_prog_state_mark(s2a_coop_prog_state *s, const char *key) {
    if (!s || !key || !key[0]) return 0;
    size_t n = strlen(key);
    if (n >= S2A_COOP_PROG_KEY) return 0;
    if (s2a_coop_prog_state_has(s, key)) return 0;
    if (s->n >= S2A_COOP_PROG_MAX) return 0;
    memcpy(s->key[s->n], key, n + 1);
    s->n++;
    return 1;
}

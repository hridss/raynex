// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include "s2a_coop_story_start.h"

#include <string.h>

static int text_ok(const char *s, size_t cap) { return s && s[0] && strlen(s) < cap; }

static void put64(uint8_t *p, uint64_t v) { memcpy(p, &v, 8); }

static void safestring_at(uint8_t *mem, uint32_t off, uint32_t text_off, uint64_t vt, const char *text) {
    uint64_t base = (uint64_t)(uintptr_t)mem, t = base + text_off;
    put64(mem + off, vt + 0x10);
    put64(mem + off + 8, t);
    memcpy(mem + text_off, text, strlen(text) + 1);
}

int s2a_coop_story_build(const s2a_coop_story_start_req *r, uint8_t *mem, size_t cap) {
    if (!r || !mem || cap < S2A_COOP_STORY_MEM) return 0;
    if (!text_ok(r->flow, S2A_COOP_STORY_ENTRY_OFF - S2A_COOP_STORY_FLOW_OFF) || !text_ok(r->entry, 0x100)) return 0;
    if (r->sname && (!r->sval || !text_ok(r->sname, 0x60) || !text_ok(r->sval, 0x60))) return 0;
    if (r->bname && !text_ok(r->bname, 0x60)) return 0;
    memset(mem, 0, S2A_COOP_STORY_MEM);
    memcpy(mem + S2A_COOP_STORY_FLOW_OFF, r->flow, strlen(r->flow) + 1);
    memcpy(mem + S2A_COOP_STORY_ENTRY_OFF, r->entry, strlen(r->entry) + 1);
    if (r->sname) {
        safestring_at(mem, S2A_COOP_STORY_NSTR_OFF, S2A_COOP_STORY_NSTR_TEXT, r->safestring_vt, r->sname);
        safestring_at(mem, S2A_COOP_STORY_VSTR_OFF, S2A_COOP_STORY_VSTR_TEXT, r->safestring_vt, r->sval);
    }
    if (r->bname) {
        safestring_at(mem, S2A_COOP_STORY_BNAME_OFF, S2A_COOP_STORY_BNAME_TEXT, r->safestring_vt, r->bname);
        mem[S2A_COOP_STORY_BVAL_OFF] = r->bval ? 1 : 0;
    }
    // req：矩阵 0x30 字节，随后 0x30 = 0x101、0x38 = meta、（0x40 与 0x48 由适配层填 actor）
    uint8_t *req = mem + S2A_COOP_STORY_REQ_OFF;
    memcpy(req, r->actor_mtx, 0x30);
    uint32_t magic = 0x101u;
    memcpy(req + 0x30, &magic, 4);
    put64(req + 0x38, (uint64_t)(uintptr_t)mem + S2A_COOP_STORY_META_OFF);
    return 1;
}

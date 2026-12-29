// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include "s2a_coop_config.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static char *trim(char *s) {
    while (*s == ' ' || *s == '\t' || *s == '\r') s++;
    char *e = s + strlen(s);
    while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r')) *--e = 0;
    return s;
}

static void put(char *dst, size_t n, const char *v) {
    if (!n) return;
    snprintf(dst, n, "%s", v);
}

// 整数值：只在整串是十进制数且在 [lo, hi] 内时写回；非法值保持缺省（与 0/1 开关的处理一致）。
static int int_in(const char *v, int lo, int hi, int *out) {
    if (!v || !*v || !out) return 0;
    char *end = NULL;
    long n = strtol(v, &end, 10);
    if (end == v || (end && *end) || n < lo || n > hi) return 0;
    *out = (int)n;
    return 1;
}

int s2a_coop_config_parse(const char *text, s2a_coop_config *out) {
    if (!out) return -1;
    memset(out, 0, sizeof *out);
    out->enabled = -1;
    out->actions = out->avatar = out->pvp = out->world = 1;
    out->duel = 0;
    out->story = out->lwhits = 1;
    out->liveworld = 0;
    out->revive = 0;   // 参考 settings.c:50：缺省关闭（正常 Game Over），不倒地带等待
    out->respawn = 0;
    out->enemy_hp = 0;
    out->prog = out->inv = out->rupees = out->hostsave = 0;
    if (!text) return 0;
    char line[512];
    while (*text) {
        size_t n = 0;
        while (text[n] && text[n] != '\n' && n + 1 < sizeof line) n++;
        memcpy(line, text, n);
        line[n] = 0;
        text += n;
        if (*text == '\n') text++;
        char *s = trim(line);
        if (!*s || *s == '#' || *s == ';') continue;
        char *eq = strchr(s, '=');
        if (!eq) continue;
        *eq = 0;
        char *k = trim(s), *v = trim(eq + 1);
        if (!strcmp(k, "enabled")) out->enabled = (*v == '0') ? 0 : (*v == '1' ? 1 : out->enabled);
        else if (!strcmp(k, "actions")) out->actions = (*v == '0') ? 0 : (*v == '1' ? 1 : out->actions);
        else if (!strcmp(k, "avatar")) out->avatar = (*v == '0') ? 0 : (*v == '1' ? 1 : out->avatar);
        else if (!strcmp(k, "pvp")) out->pvp = (*v == '0') ? 0 : (*v == '1' ? 1 : out->pvp);
        else if (!strcmp(k, "world")) out->world = (*v == '0') ? 0 : (*v == '1' ? 1 : out->world);
        else if (!strcmp(k, "duel")) out->duel = (*v == '0') ? 0 : (*v == '1' ? 1 : out->duel);
        else if (!strcmp(k, "story")) out->story = (*v == '0') ? 0 : (*v == '1' ? 1 : out->story);
        else if (!strcmp(k, "liveworld")) out->liveworld = (*v == '0') ? 0 : (*v == '1' ? 1 : out->liveworld);
        else if (!strcmp(k, "lwhits")) out->lwhits = (*v == '0') ? 0 : (*v == '1' ? 1 : out->lwhits);
        else if (!strcmp(k, "revive")) int_in(v, 0, 3, &out->revive);
        else if (!strcmp(k, "respawn")) int_in(v, 0, 2, &out->respawn);
        else if (!strcmp(k, "enemy_hp")) int_in(v, 0, 400, &out->enemy_hp);
        else if (!strcmp(k, "prog")) out->prog = (*v == '0') ? 0 : (*v == '1' ? 1 : out->prog);
        else if (!strcmp(k, "inv")) out->inv = (*v == '0') ? 0 : (*v == '1' ? 1 : out->inv);
        else if (!strcmp(k, "rupees")) out->rupees = (*v == '0') ? 0 : (*v == '1' ? 1 : out->rupees);
        else if (!strcmp(k, "hostsave")) out->hostsave = (*v == '0') ? 0 : (*v == '1' ? 1 : out->hostsave);
        else if (!strcmp(k, "peer")) put(out->peer, sizeof out->peer, v);
        else if (!strcmp(k, "code")) put(out->code, sizeof out->code, v);
        else if (!strcmp(k, "name")) put(out->name, sizeof out->name, v);
    }
    return 0;
}

static int read_all(const char *path, char *buf, size_t cap) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    size_t n = fread(buf, 1, cap - 1, f);
    buf[n] = 0;
    fclose(f);
    return 1;
}

int s2a_coop_config_resolve(s2a_coop_config *out, const char *docs_coop_ini, char *src, size_t src_cap) {
    if (!out) return 0;
    s2a_coop_config_parse(NULL, out);   // 仅用环境变量加入时也沿用同一套玩法缺省值
    if (src && src_cap) src[0] = 0;
    char path[1200];
    const char *cf = getenv("S2A_COOP_CONFIG");
    if (cf && !*cf) cf = NULL;
    if (!cf && docs_coop_ini && *docs_coop_ini && access(docs_coop_ini, R_OK) == 0) cf = docs_coop_ini;
    if (!cf) {
        const char *home = getenv("HOME");
        if (home && *home) {
            snprintf(path, sizeof path, "%s/Library/Application Support/Raynex/coop.ini", home);
            if (access(path, R_OK) == 0) cf = path;
        }
    }
    if (cf && *cf) {
        char text[4096];
        if (read_all(cf, text, sizeof text)) {
            s2a_coop_config_parse(text, out);
            if (src && src_cap) snprintf(src, src_cap, "%s", cf);
        }
    }
    const char *ep = getenv("S2A_COOP_PEER"), *ec = getenv("S2A_COOP_CODE"), *en = getenv("S2A_COOP_NAME");
    int env_peer = ep && *ep;
    if (env_peer) put(out->peer, sizeof out->peer, ep);
    if (ec && *ec) put(out->code, sizeof out->code, ec);
    if (en && *en) put(out->name, sizeof out->name, en);
    if (!out->code[0]) return 0;
    if (out->peer[0]) return out->enabled != 0 || env_peer;
    return out->enabled == 1;   // 无对端 + 明确 enabled=1：Raynex 开房（N4）
}

static int done, result;
static s2a_coop_config cache;
static char csrc[1200];

void s2a_coop_config_reset(void) {
    done = result = 0;
    memset(&cache, 0, sizeof cache);
    csrc[0] = 0;
}

int s2a_coop_config_get(const char *docs_coop_ini, s2a_coop_config *out, char *src, size_t src_cap) {
    if (!done) {
        result = s2a_coop_config_resolve(&cache, docs_coop_ini, csrc, sizeof csrc);
        done = 1;
    }
    if (out) *out = cache;
    if (src && src_cap) snprintf(src, src_cap, "%s", csrc);
    return result;
}

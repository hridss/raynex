// SPDX-License-Identifier: Apache-2.0
// 访客从 SWCE 收到的单只敌人，包龄和条目年龄分开控制。
static s2a_coop_enemy_entry incoming, sent;
static int entry_ms, deleted, reject_delete;
int fixture_host(void) { return self_id == 0; }
int fixture_enemy_hp(void) { return 150; }
int fixture_remote_count(void) { return 1; }
int fixture_enemies(s2a_coop_enemy_packet *p, int *age) {
    *p = (s2a_coop_enemy_packet){.count=1, .e={incoming}};
    *age = 0;
    return 1;
}
int fixture_enemy_flags(uint32_t id, uint32_t *flags, int *age) {
    if (id != incoming.hash) return 0;
    *flags = incoming.flags;
    *age = entry_ms;
    return 1;
}
int fixture_enemy_damage(uint32_t id, uint32_t *damage) {
    if (id != incoming.hash) return 0;
    *damage = incoming.damage;
    return 1;
}
int fixture_enemy_pos(uint32_t id, float pos[3], float rot[4], int *age, char *as, size_t cap) {
    if (id != incoming.hash || !(incoming.flags & S2A_COOP_ENEMY_POS)) return 0;
    if (pos) memcpy(pos, incoming.pos, sizeof incoming.pos);
    if (rot) memcpy(rot, incoming.rot, sizeof incoming.rot);
    if (as && cap) as[0] = 0;
    *age = entry_ms;
    return 1;
}
void fixture_enemy_publish(const s2a_coop_enemy_entry *entries, int count) {
    sent = count ? entries[0] : (s2a_coop_enemy_entry){0};
}
static uint64_t fixture_enemy_delete(uint64_t a, uint64_t reason) {
    assert(proc_alive(a) && !(ld32(a+ENEMY_FLAGS) & ENEMY_SKIP_AI));
    if (reject_delete) return 0;
    ++deleted;
    return 1;
}
static void test_enemies(void) {
    uint8_t *mem = calloc(1, 0x4000);
    assert(mem);
    g_wb = (uintptr_t)mem; g_ws = 0x4000;
    uint64_t a = g_wb, u = a + 0x2000, b = a + 0x3000;
    st64(a+PROC_UNIT, u); st64(a+PROC_ID, 7);
    st64(u+UNIT_ACTOR, a); st64(u+UNIT_ID, 7);
    int32_t *life = (int32_t *)(uintptr_t)(a+ENEMY_LIFE);
    const float me[3] = {12,0,0};
    self_id = 1;
    enemy_slot *e = g_enemies;
    g_enemy_n = 1;
    *e = (enemy_slot){.hash=3191634263u,.actor=a,.unit=u,.unit_id=7,.name="Enemy_Bokoblin_Guard_Junior"};
    incoming = (s2a_coop_enemy_entry){.hash=e->hash,.flags=3,.damage=9};
    *life = 1;
    enemy_life_tick(0, a, me);
    assert(*life == 1 && !e->base && !e->hp_pct && !(sent.flags & S2A_COOP_ENEMY_LOADED));
    st64(a+0x190, u); st64(u+0x78, b); st64(b, RIGID_BODY_VT);
    *life = 13;
    enemy_life_tick(0, a, me);
    enemy_life_tick(0, a, me);
    assert(e->base == 32 && *life == 23 && e->following);
    self_id = 0;
    enemy_life_tick(0, a, me);
    assert(e->mine && !e->following && (sent.flags & S2A_COOP_ENEMY_POS));
    self_id = 1;
    incoming.damage = 32;
    enemy_life_tick(0, a, me);
    assert(!*life && !(ld32(a+ENEMY_FLAGS) & ENEMY_SKIP_AI) && !e->following);
    assert(!(sent.flags & S2A_COOP_ENEMY_LOADED));

    // 原端已卸载，但快照仍保留 SPAWNED。副本必须解除 AI 冻结并回收，不能转成本地敌人。
    const enemy_slot copy = {.hash=0xc282f30bu,.name="Enemy_Keese",.spawned=1,.actor=a,.unit=u,.unit_id=7,
                             .following=1,.base=1,.last=1};
    *life = 1;
    *e = copy;
    incoming = (s2a_coop_enemy_entry){.hash=e->hash,.flags=8};
    enemy_set_ai_off(a, 1);
    enemy_life_tick(0, a, me);
    enemy_spawn_copy_tick(0, a);
    assert(deleted == 1 && !e->actor && !e->mine);
    *e = copy;
    incoming.flags = 11;
    entry_ms = 2999;
    enemy_spawn_copy_tick(0, a);
    assert(e->actor && deleted == 1);
    entry_ms = 3000;
    enemy_spawn_copy_tick(0, a);
    assert(deleted == 2 && !e->actor);
    *e = copy;
    e->unit_id++;
    enemy_spawn_copy_tick(0, a);
    assert(deleted == 2);
    *e = copy;
    e->native = 1;
    entry_ms = 0;
    st64(u+0x78, 0);
    enemy_life_tick(0, a, me);
    assert(e->mine && (sent.flags & 0x8b) == 0x8b);
    *e = copy;
    e->dead_ns = coop_mono_ns();
    enemy_spawn_copy_tick(0, a);
    assert(deleted == 2 && e->actor);
    e->dead_ns -= 3000000000ull;
    enemy_spawn_copy_tick(0, a);
    assert(deleted == 3 && !e->actor && e->dead_ns);
    // 敌人从合并缓存消失时，继续用这只怪最后一次的时间；原生拒绝删除时不丢引用。
    incoming.hash = 0;
    *e = copy;
    e->remote_seen_ns = coop_mono_ns();
    enemy_spawn_copy_tick(0, a);
    assert(e->actor && deleted == 3);
    e->remote_seen_ns -= 3100000000ull;
    reject_delete = 1;
    enemy_spawn_copy_tick(0, a);
    assert(e->actor && e->retry_ns && deleted == 3);
    reject_delete = 0;
    e->retry_ns = 0;
    enemy_spawn_copy_tick(0, a);
    assert(!e->actor && deleted == 4);
    // 骷髅身体倒地后还能重组，不能作为固定怪的永久死亡发送。
    *e = copy;
    strcpy(e->name, "Enemy_Bokoblin_Bone_Junior");
    e->spawned = 0;
    *life = 0;
    enemy_life_tick(0, a, me);
    assert(!e->gone_sent && !e->dead_ns && !e->following);
    *e = (enemy_slot){0};
    g_enemy_n = 0; g_wb = g_ws = 0;
    free(mem);
    puts("ok   休眠敌人、加成后扣血、房主主控、死亡解冻、卸载与过期副本回收、句柄复用、蝙蝠位置");
}

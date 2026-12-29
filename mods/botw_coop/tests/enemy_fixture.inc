// SPDX-License-Identifier: Apache-2.0
// 访客从 SWCE 收到的单只敌人，包龄和条目年龄分开控制。
static s2a_coop_enemy_entry incoming, sent;
static int entry_ms, delete_attempts, deleted, reject_delete;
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
    ++delete_attempts;
    if (reject_delete) return 0;
    ++deleted;
    return 1;
}
static void enemy_frame(uint64_t a, const float me[3], int ms) {
    entry_ms = ms;
    enemy_life_tick(0, a, me);
    enemy_spawn_copy_tick(0, a);
}
static void assert_copy_waiting(const enemy_slot *e, uint64_t a) {
    assert(e->actor == a && enemy_attached(e) && !e->mine && !e->following && !e->body);
    assert((ld32(a+ENEMY_FLAGS) & ENEMY_SKIP_AI) && sent.flags == S2A_COOP_ENEMY_LOADED);
    assert(!e->put_ns && !e->last_host_as[0] && !e->melee_have_prev && !e->melee_as[0]);
    assert(!e->melee_prev_ns && !e->melee_hit_ns);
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

    // 逐帧先结算生命再回收。位置过期后，旧挥击和旧刚体都不能带到恢复后的第一帧。
    const enemy_slot copy = {.hash=0xc282f30bu,.name="Enemy_Keese",.spawned=1,.actor=a,.unit=u,.unit_id=7,
                             .following=1,.base=1,.last=1};
    *life = 1;
    *e = copy;
    e->body = b;
    incoming = (s2a_coop_enemy_entry){.hash=e->hash,.flags=11,.rot={0,0,0,1}};
    enemy_frame(a, me, 999);
    assert(e->following && e->put_ns && (ld32(a+ENEMY_FLAGS) & ENEMY_SKIP_AI));
    e->melee_prev_ns = e->melee_hit_ns = coop_mono_ns();
    e->melee_have_prev = 1;
    strcpy(e->melee_as, "Attack");
    strcpy(e->last_host_as, "Attack");
    enemy_frame(a, me, 1000);
    assert_copy_waiting(e, a);
    enemy_set_ai_off(a, 0);
    enemy_frame(a, me, 2999);
    assert_copy_waiting(e, a);
    assert(!delete_attempts);
    incoming.pos[0] = 2;
    st64(u+0x78, 0);
    enemy_set_ai_off(a, 0);
    enemy_frame(a, me, 0);
    assert_copy_waiting(e, a);
    uint64_t next_body = b + 0x400;
    st64(next_body, RIGID_BODY_VT);
    st64(u+0x78, next_body);
    enemy_frame(a, me, 0);
    assert(e->following && e->body == next_body && !e->mine && (ld32(a+ENEMY_FLAGS) & ENEMY_SKIP_AI));
    enemy_frame(a, me, 0);
    assert(e->put_ns && *(float *)(uintptr_t)(next_body+0x1a0) == 2 && !ld32(b+0x1a0));
    e->body = 0;
    enemy_frame(a, me, 0);
    assert_copy_waiting(e, a);
    enemy_frame(a, me, 0);
    assert(e->following && e->body == next_body);

    // 多来源查询会在 1000 ms 清 POS，条目仍有年龄。3000 ms 当帧就应尝试删除。
    incoming.flags &= ~S2A_COOP_ENEMY_POS;
    uint64_t last_pos = e->remote_seen_ns;
    enemy_frame(a, me, 1000);
    assert_copy_waiting(e, a);
    enemy_frame(a, me, 2999);
    assert_copy_waiting(e, a);
    assert(!delete_attempts && e->remote_seen_ns == last_pos);
    reject_delete = 1;
    enemy_frame(a, me, 3000);
    assert(delete_attempts == 1 && !deleted && e->retry_ns);
    assert_copy_waiting(e, a);
    reject_delete = 0;
    enemy_frame(a, me, 3001);
    assert(delete_attempts == 1 && !deleted);
    assert_copy_waiting(e, a);
    e->retry_ns = 0;
    enemy_frame(a, me, 3500);
    assert(delete_attempts == 2 && deleted == 1 && !e->actor);
    // 只有 LOADED 的新报告不能续期。
    *e = copy;
    last_pos = e->remote_seen_ns = coop_mono_ns() - 2000000000ull;
    enemy_frame(a, me, 0);
    assert_copy_waiting(e, a);
    assert(e->remote_seen_ns == last_pos);
    e->remote_seen_ns -= 1100000000ull;
    enemy_frame(a, me, 0);
    assert(deleted == 2 && !e->actor);
    delete_attempts = deleted = 0;
    // 同样的位置断收，固定怪在访客端应当能接管。
    *e = copy;
    e->spawned = 0;
    incoming.flags = S2A_COOP_ENEMY_LOADED | S2A_COOP_ENEMY_POS;
    enemy_set_ai_off(a, 1);
    enemy_frame(a, me, 1000);
    assert(e->mine && !e->following && !(ld32(a+ENEMY_FLAGS) & ENEMY_SKIP_AI) && (sent.flags & S2A_COOP_ENEMY_POS));
    // 原端已卸载，但快照仍保留 SPAWNED。副本必须解除 AI 冻结并回收，不能转成本地敌人。
    *e = copy;
    incoming = (s2a_coop_enemy_entry){.hash=e->hash,.flags=8};
    enemy_set_ai_off(a, 1);
    enemy_frame(a, me, 0);
    assert(deleted == 1 && !e->actor && !e->mine);
    *e = copy;
    incoming.flags = 11;
    enemy_frame(a, me, 2999);
    assert(e->actor && deleted == 1);
    enemy_frame(a, me, 3000);
    assert(deleted == 2 && !e->actor);
    *e = copy;
    e->unit_id++;
    enemy_frame(a, me, 3000);
    assert(deleted == 2 && !(ld32(a+ENEMY_FLAGS) & ENEMY_SKIP_AI));
    *e = copy;
    e->native = 1;
    st64(u+0x78, 0);
    enemy_frame(a, me, 3000);
    assert(e->mine && (sent.flags & 0x8b) == 0x8b && !(ld32(a+ENEMY_FLAGS) & ENEMY_SKIP_AI));
    *e = copy;
    *life = 0;
    enemy_set_ai_off(a, 1);
    enemy_frame(a, me, 0);
    assert(deleted == 2 && e->actor && e->dead_ns && !(ld32(a+ENEMY_FLAGS) & ENEMY_SKIP_AI));
    e->dead_ns -= 3000000000ull;
    incoming.flags &= ~S2A_COOP_ENEMY_POS;
    enemy_frame(a, me, 0);
    assert(deleted == 3 && !e->actor && e->dead_ns);
    // 敌人从合并缓存消失时，继续用这只怪最后一次的时间；原生拒绝删除时不丢引用。
    incoming.hash = 0;
    *e = copy;
    *life = 1;
    e->remote_seen_ns = coop_mono_ns();
    enemy_frame(a, me, 0);
    assert_copy_waiting(e, a);
    assert(deleted == 3);
    e->remote_seen_ns -= 3100000000ull;
    reject_delete = 1;
    enemy_frame(a, me, 0);
    assert(e->actor && e->retry_ns && deleted == 3 && (ld32(a+ENEMY_FLAGS) & ENEMY_SKIP_AI));
    reject_delete = 0;
    e->retry_ns = 0;
    enemy_frame(a, me, 0);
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
    puts("ok   休眠敌人、加成后扣血、固定怪接管、死亡解冻、副本等待与恢复、卸载与过期回收、删除重试、句柄复用、蝙蝠位置");
}

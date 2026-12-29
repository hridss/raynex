// SPDX-License-Identifier: Apache-2.0
// 1.9.0 模型实例的材质接口（SavageWind-Coop avatar.inc）。只更新队友护甲替身的实例 uniform，
// 不改共享贴图、装备 StainColor 和存档。换装或离开时随替身销毁。
static int cloth_method(uint64_t main, uint64_t f) {
    return !(f & 3) && f >= main && f - main < 0x3000000;
}

static int cloth_unit(uint64_t main, uint64_t unit, uint64_t key, uint64_t rgba) {
    if (!in_window(unit, 0x130)) return 0;
    uint64_t vt = ld64(unit), mats = ld64(unit + 0x128);
    if (!in_window(vt, 0x160)) return 0;
    uint64_t count = ld64(vt + 0xb8), lookup = ld64(vt + 0xd0), apply = ld64(vt + 0x158);
    if (!cloth_method(main, count) || !cloth_method(main, lookup) || !cloth_method(main, apply)) return 0;
    int n = ((int (*)(uint64_t))(uintptr_t)count)(unit);
    if (n < 1 || n > 64 || !in_window(mats, n * 0x80)) return 0;
    int writes = 0;
    for (int i = 0; i < n; i++) {
        uint64_t res = ld64(mats + i * 0x80);
        if (!in_window(res, 0x18)) continue;
        uint64_t name = ld64(res + 0x10);
        if (!in_window(name, 2)) continue;
        unsigned len = ld16(name);
        char buf[64];
        if (!len || len >= sizeof buf || !in_window(name + 2, len)) continue;
        memcpy(buf, (void *)(uintptr_t)(name + 2), len);
        buf[len] = 0;
        if (!coop_cloth(buf)) continue;
        int idx = (int)((fn3_t)(uintptr_t)lookup)(unit, i, key);
        if (idx < 0) continue;
        ((fn4_t)(uintptr_t)apply)(unit, i, idx, rgba);
        writes++;
    }
    return writes;
}

static int cloth_peer_actor(uint64_t main, uint64_t actor) {
    if (!in_window(actor, 0x4e8)) return 0;
    uint64_t model = ld64(actor + 0x4e0);
    if (!in_window(model, 0x48)) return 0;
    int n = (int)ld32(model + 0x38);
    uint64_t units = ld64(model + 0x40);
    if (n < 1 || n > 8 || !in_window(units, 8*n)) return 0;
    uint64_t vt = ld64(main + A_SAFESTRING_VT_SLOT);
    if (!in_window(vt, 0x18)) return 0;
    struct { uint64_t vt; const char *text; } key = {vt + 0x10, "uk_damage_color"};
    float rgba[4] = {coop_peer_blue[0], coop_peer_blue[1], coop_peer_blue[2], .30f};
    int writes = 0;
    for (int i = 0; i < n; i++) {
        uint64_t slot = ld64(units + i*8);
        if (in_window(slot, 8))
            writes += cloth_unit(main, ld64(slot), (uintptr_t)&key, (uintptr_t)rgba);
    }
    return writes;
}

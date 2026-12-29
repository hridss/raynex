// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// 四进程 UDP 回环。共享内存只同步测试步骤和读数，事件、会话握手与 ACK 全走生产网络层。
#include "../src/s2a_coop_inv.h"
#include "../src/s2a_coop_pvp.h"
#include "../src/s2a_coop_sched.h"
#include "../src/s2a_coop_status.h"

#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

void s2a_coop_net_prepare(void);
void s2a_coop_net_frame(const float pos[3], float yaw, float speed, int anim, int anim_seq, int anim_upper,
                        int anim_upper_seq);
void s2a_coop_net_stop(void);
int s2a_coop_net_my_id(void);
uint64_t s2a_coop_net_session(void);
int s2a_coop_net_status(s2a_coop_status *out);
int s2a_coop_net_send_event(uint16_t type, const void *data, int len);
int s2a_coop_net_take_sharedinv(s2a_coop_sharedinv *out);
int s2a_coop_net_take_areafx(s2a_coop_area_fx *out);
int s2a_coop_net_take_dish_offer(s2a_coop_dish_offer *out);
int s2a_coop_net_take_dish_result(s2a_coop_dish_result *out);
int s2a_coop_net_pending_event_count(void);

enum { JOIN, BURST, TRADE, PARTIAL, DRAIN, FILL, RELAY, RESUME, DONE };
typedef struct {
    atomic_int phase, failed;
    int sender, receiver, slow;
    struct {
        _Atomic uint64_t session;
        atomic_int posted, pending, shared, areas, offers, results;
    } peer[4];
} room;
static room *r;
static int me;
static double deadline;

static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}

static void fail(const char *check) {
    if (!atomic_exchange(&r->failed, 1)) {
        fprintf(stderr, "queue id=%d phase=%d: %s\n", me, r->phase, check);
        for (int i = 0; i < 4; i++)
            fprintf(stderr, "  id=%d pending=%d shared=%d areas=%d offers=%d results=%d\n", i,
                    r->peer[i].pending, r->peer[i].shared, r->peer[i].areas, r->peer[i].offers, r->peer[i].results);
    }
}
#define CHECK(cond) do { if (!(cond)) { fail(#cond); return; } } while (0)
#define WAIT(cond) do {                           \
    while (!(cond)) {                             \
        if (r->failed) return;                    \
        if (now_ms() >= deadline) {               \
            fail(#cond);                          \
            return;                               \
        }                                         \
        tick();                                   \
    }                                             \
} while (0)

static int send_area(int marker) {
    s2a_coop_area_fx e = {.kind = S2A_COOP_AREAFX_ARROW, .flags = S2A_COOP_ARROW_NORMAL, .damage = 4,
                          .pos = {marker, 41, 42}, .dir = {0, 0, 1}};
    return s2a_coop_net_send_event(S2A_COOP_EV_AREAFX, &e, sizeof e);
}

static int send_offer(int to, int id) {
    s2a_coop_dish_offer o = {.from = r->peer[me].session, .to = to ? 0 : r->peer[0].session, .id = id,
                             .area = 1, .from_pid = me, .to_pid = to, .dish = {.name = "Item_Cook_Apple"}};
    uint8_t body[S2A_COOP_DISH_OFFER_SIZE];
    s2a_coop_dish_offer_encode(&o, body);
    return s2a_coop_net_send_event(S2A_COOP_EV_DISH, body, sizeof body);
}

static int send_result_to(int to, uint64_t session, int id) {
    s2a_coop_dish_result a = {.from = r->peer[me].session, .to = session, .id = id,
                              .from_pid = me, .to_pid = to};
    uint8_t body[S2A_COOP_DISH_RESULT_SIZE];
    s2a_coop_dish_result_encode(&a, body);
    return s2a_coop_net_send_event(S2A_COOP_EV_DISH_RESULT, body, sizeof body);
}

static int send_result(int to, int id) {
    return send_result_to(to, r->peer[to].session, id);
}

static void tick(void) {
    static int next[4], replies, requests;
    const float pos[] = {1, 2, 3};
    nanosleep(&(struct timespec){0, 5000000}, NULL);
    s2a_coop_net_frame(pos, 0, 0, 0, 0, 0, 0);
    if (me < 0) {
        s2a_coop_status st;
        if (!s2a_coop_net_status(&st) || st.players != 4) return;
        me = s2a_coop_net_my_id();
        CHECK(me >= 0 && me <= 3);
        r->peer[me].session = s2a_coop_net_session();
    }
    int phase = r->phase;
    s2a_coop_sharedinv item;
    int limit = me ? 16 : phase >= DRAIN ? 24 : phase == PARTIAL ? 3 : 0;
    while (r->peer[me].shared < limit && s2a_coop_net_take_sharedinv(&item)) {
        CHECK(item.delta >= 1 && item.delta <= 24);
        int from = (item.delta - 1) / 8 + 1;
        next[from]++;
        CHECK(from != me && next[from] <= 8 && item.delta == (from - 1) * 8 + next[from]);
        r->peer[me].shared++;
    }
    if (me || phase >= DRAIN) CHECK(!s2a_coop_net_take_sharedinv(NULL));
    s2a_coop_area_fx fx;
    while (s2a_coop_net_take_areafx(&fx)) {
        CHECK(me != r->sender && fx.pos[0] == 41 + r->peer[me].areas);
        r->peer[me].areas++;
    }
    s2a_coop_dish_offer o;
    while (s2a_coop_net_take_dish_offer(&o)) {
        CHECK(o.from_pid == (o.id == 4 ? r->receiver : r->sender) && o.from == r->peer[o.from_pid].session);
        CHECK(o.to_pid == me && o.to == r->peer[me].session);
        CHECK((me == r->receiver && o.id == 1) || (!me && o.id == 2) || (me == r->slow && (o.id == 3 || o.id == 4)));
        CHECK(!(requests & (1 << o.id)));
        requests |= 1 << o.id;
        if (o.id <= 2) CHECK(send_result(o.from_pid, (int)o.id));
        r->peer[me].offers++;
    }
    s2a_coop_dish_result a;
    while ((phase < FILL || me != r->slow || phase >= RESUME) && s2a_coop_net_take_dish_result(&a)) {
        CHECK(a.to_pid == me && a.to == r->peer[me].session && a.from_pid < 4 && a.from == r->peer[a.from_pid].session);
        if (a.id >= 100) {
            CHECK(me == r->slow && !a.from_pid && a.id == 100u + r->peer[me].results);
        } else {
            CHECK(me == r->sender && ((a.id == 1 && a.from_pid == r->receiver) || (a.id == 2 && !a.from_pid)));
            CHECK(!(replies & (1 << a.id)));
            replies |= 1 << a.id;
        }
        r->peer[me].results++;
    }
    r->peer[me].pending = s2a_coop_net_pending_event_count();
}

static int pending(void) {
    return r->peer[0].pending + r->peer[1].pending + r->peer[2].pending + r->peer[3].pending;
}

static void guest(void) {
    WAIT(me > 0 && r->phase >= BURST);
    for (int i = 1; i <= 8; i++) {
        s2a_coop_sharedinv e = {.kind = S2A_COOP_SINV_ITEM, .delta = (me - 1) * 8 + i, .name = "Item_Fruit_A"};
        uint8_t body[S2A_COOP_SHAREDINV_SIZE];
        s2a_coop_sharedinv_encode(&e, body);
        CHECK(s2a_coop_net_send_event(S2A_COOP_EV_SHAREDINV, body, sizeof body));
    }
    // 等到下一次 20 Hz 发送，再通知房主三条链各自的第一包已发出。
    nanosleep(&(struct timespec){0, S2A_COOP_STATE_INTERVAL_NS}, NULL);
    tick();
    CHECK(r->peer[me].pending == 8);
    r->peer[me].posted = 1;
    WAIT(r->phase >= TRADE);
    if (me == r->sender) {
        // 回执指向另一席位的会话。房主应确认并忽略它，后续有效事件仍要送达。
        CHECK(send_result_to(r->receiver, r->peer[r->slow].session, 9));
        CHECK(send_area(41) && send_offer(r->receiver, 1) && send_offer(0, 2));
    }
    WAIT(r->phase >= RELAY);
    if (me == r->sender) CHECK(send_area(42) && send_offer(r->slow, 3));
    if (me == r->receiver) CHECK(send_offer(r->slow, 4));
    WAIT(r->phase == DONE);
}

static void host(void) {
    WAIT(me == 0 && r->peer[1].session && r->peer[2].session && r->peer[3].session);
    r->phase = BURST;
    // 三包都进入 UDP 缓冲后才跑下一帧。房主在此之前不收包，也不取背包队列。
    while (!(r->peer[1].posted && r->peer[2].posted && r->peer[3].posted)) {
        CHECK(!r->failed && now_ms() < deadline);
        nanosleep(&(struct timespec){0, 1000000}, NULL);
    }
    WAIT(r->peer[1].pending + r->peer[2].pending + r->peer[3].pending <= 8);
    int blocked = 1;
    while (blocked <= 3 && r->peer[blocked].pending != 8) blocked++;
    CHECK(blocked <= 3);
    // 任选一条已确认的链，在房主背包队列仍满时传特效、访客间交易和给房主的交易。
    r->sender = blocked == 1 ? 2 : 1;
    r->receiver = (1 + 2 + 3) - r->sender - blocked;
    r->slow = blocked;
    r->phase = TRADE;
    WAIT(r->peer[0].areas == 1 && r->peer[r->sender].results == 2 && pending() == 8);
    double until = now_ms() + 250;
    while (now_ms() < until) {
        tick();
        CHECK(r->peer[blocked].pending == 8 && pending() == 8);
    }
    r->phase = PARTIAL;
    WAIT(r->peer[0].shared == 3 && r->peer[blocked].pending == 5);
    r->phase = DRAIN;
    WAIT(r->peer[0].shared == 24 && r->peer[1].shared == 16 && r->peer[2].shared == 16 &&
         r->peer[3].shared == 16 && pending() == 0);

    // 让第三位访客暂停取回执。先占满其 8 个接收槽，再占满房主发给它的 128 个发送槽。
    r->phase = FILL;
    for (int i = 0; i < 8; i++) CHECK(send_result(blocked, 100 + i));
    WAIT(s2a_coop_net_pending_event_count() == 0);
    for (int i = 0; i < 128; i++) CHECK(send_result(blocked, 108 + i));
    CHECK(!send_result(blocked, 236) && s2a_coop_net_pending_event_count() == 128);
    // 房主本地广播若只进入部分队列，调用方会把漏发当成功，或在重试时重复投递。
    CHECK(!send_area(99) && s2a_coop_net_pending_event_count() == 128);
    r->phase = RELAY;
    WAIT(r->peer[0].areas == 2 && r->peer[r->receiver].areas == 2 && r->peer[r->sender].pending == 2 &&
         r->peer[r->receiver].pending == 1);
    until = now_ms() + 250;
    while (now_ms() < until) {
        tick();
        CHECK(s2a_coop_net_pending_event_count() >= 128 && r->peer[r->sender].pending == 2 &&
              r->peer[r->receiver].pending == 1);
    }
    r->phase = RESUME;
    WAIT(r->peer[blocked].results == 136 && r->peer[blocked].areas == 2 && r->peer[blocked].offers == 2 &&
         pending() == 0);
    for (int i = 0; i < 4; i++) {
        CHECK(r->peer[i].offers == (i == blocked ? 2 : i != r->sender));
        CHECK(r->peer[i].results == (i == blocked ? 136 : i == r->sender ? 2 : 0));
        CHECK(r->peer[i].areas == (i == r->sender ? 0 : 2));
    }
    r->phase = DONE;
}

static int run(int index, int port) {
    char path[] = "/tmp/s2a-queue-XXXXXX", ps[16];
    int fd = mkstemp(path);
    if (fd < 0) return 2;
    if (index) dprintf(fd, "peer=127.0.0.1:%d\n", port);
    dprintf(fd, "enabled=1\ncode=abc123\nname=Test\n");
    close(fd);
    snprintf(ps, sizeof ps, "%d", port + index);
    unsetenv("S2A_COOP_PEER");
    unsetenv("S2A_COOP_CODE");
    setenv("S2A_COOP_CONFIG", path, 1);
    setenv("S2A_COOP_PORT", ps, 1);
    s2a_coop_net_prepare();
    unlink(path);
    me = -1;
    deadline = now_ms() + 8000;
    if (index) guest();
    else host();
    s2a_coop_net_stop();
    return r->failed ? 1 : 0;
}

int main(void) {
    r = mmap(NULL, sizeof *r, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANON, -1, 0);
    if (r == MAP_FAILED) return 2;
    int port = 30000 + (int)(getpid() % 4000) * 4;
    pid_t child[3];
    for (int i = 0; i < 3; i++) {
        child[i] = fork();
        if (child[i] < 0) { r->failed = 1; return 2; }
        if (!child[i]) _exit(run(i + 1, port));
    }
    int bad = run(0, port);
    for (int i = 0; i < 3; i++) {
        int status = 0;
        if (waitpid(child[i], &status, 0) != child[i] || !WIFEXITED(status) || WEXITSTATUS(status)) bad = 1;
    }
    if (bad) {
        puts("✗ t_s2a_coop_net_queue");
        return 1;
    }
    puts("✓ t_s2a_coop_net_queue（四人 24 条，满队列保留 8 → 5 → 0，定向交易与中继补发）");
    return 0;
}

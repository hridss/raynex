// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// coop.ini 解析单测：键值、注释 / 空行、空白、enabled、长度截断。
#include "../src/s2a_coop_config.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("✗ %s\n", what); fails++; } } while (0)

int main(void) {
    s2a_coop_config c;
    const char *text =
        "# co-op\n"
        " enabled = 1 \n"
        "peer= 192.168.1.9:47000 \n"
        "code = abc123\n"
        "name=Raynex Player\n";
    CHECK(s2a_coop_config_parse(text, &c) == 0, "解析成功");
    CHECK(c.enabled == 1, "enabled=1");
    CHECK(strcmp(c.peer, "192.168.1.9:47000") == 0, "peer 去空白");
    CHECK(strcmp(c.code, "abc123") == 0, "code");
    CHECK(strcmp(c.name, "Raynex Player") == 0, "name 保留内部空格");
    CHECK(c.actions == 1 && c.avatar == 1 && c.pvp == 1 && c.world == 1, "R3 开关缺省全开");

    CHECK(s2a_coop_config_parse("", &c) == 0 && c.enabled == -1 && !c.peer[0], "空文本 = 未写");
    CHECK(s2a_coop_config_parse("enabled=0\npeer=x\n", &c) == 0 && c.enabled == 0 && !strcmp(c.peer, "x"), "enabled=0");
    CHECK(s2a_coop_config_parse("actions=0\navatar=0\npvp=0\nworld=0\nduel=1\n", &c) == 0 &&
          c.actions == 0 && c.avatar == 0 && c.pvp == 0 && c.world == 0 && c.duel == 1, "R3 逐项关闭 + 决斗开关");
    CHECK(s2a_coop_config_parse("duel=0\n", &c) == 0 && c.duel == 0, "决斗缺省关");
    CHECK(s2a_coop_config_parse("actions=2\navatar=x\n", &c) == 0 && c.actions == 1 && c.avatar == 1,
          "非法开关值保持缺省");
    CHECK(s2a_coop_config_parse("garbage\npeer=a\n", &c) == 0 && !strcmp(c.peer, "a"), "无等号行忽略");
    CHECK(s2a_coop_config_parse("name=123456789012345678901234567890\n", &c) == 0 &&
          strlen(c.name) == sizeof c.name - 1, "name 截断到 23 字节");

    // F1 房规缺省（参考 settings.c 默认：共享剧情开、友伤开、菜单世界停、菜单内可被友伤、复活限时、复活点队友）
    CHECK(s2a_coop_config_parse("", &c) == 0 && c.story == 1 && c.liveworld == 0 && c.lwhits == 1 &&
          c.revive == 0 && c.respawn == 0 && c.enemy_hp == 0, "房规缺省值（复活缺省关闭，对齐参考 settings.c:50）");
    CHECK(s2a_coop_config_parse("pvp=0\nstory=0\nliveworld=1\nlwhits=0\nrevive=0\nrespawn=2\nenemy_hp=3\n", &c) == 0 &&
          c.pvp == 0 && c.story == 0 && c.liveworld == 1 && c.lwhits == 0 && c.revive == 0 && c.respawn == 2 &&
          c.enemy_hp == 3, "房规逐项读取");
    CHECK(s2a_coop_config_parse("revive=9\nrespawn=7\nenemy_hp=x\n", &c) == 0 && c.revive == 0 && c.respawn == 0 &&
          c.enemy_hp == 0, "房规越界/非数值保持缺省");
    CHECK(s2a_coop_config_parse("revive=2abc\n", &c) == 0 && c.revive == 0, "房规尾部杂字符不生效");
    CHECK(s2a_coop_config_parse("", &c) == 0 && c.prog == 0 && c.inv == 0 && c.rupees == 0 && c.hostsave == 0,
          "共享选项缺省全关");
    CHECK(s2a_coop_config_parse("prog=1\ninv=1\nrupees=1\nhostsave=1\n", &c) == 0 && c.prog == 1 && c.inv == 1 &&
          c.rupees == 1 && c.hostsave == 1, "共享选项逐项读取");
    CHECK(s2a_coop_config_parse("inv=0\nworld=1\n", &c) == 0 && c.inv == 0 && c.world == 1,
          "世界开而背包关可并存");

    // 统一解析：文件优先级、环境覆盖、enabled=0、缺项
    {
        char dir[] = "/tmp/s2a-cfg-XXXXXX";
        CHECK(mkdtemp(dir) != NULL, "临时目录");
        char home[256], fcfg[300], fdocs[300], fhome[400], fhomeconf[300];
        snprintf(home, sizeof home, "%s/home", dir);
        snprintf(fhomeconf, sizeof fhomeconf, "%s/Library/Application Support/Raynex", home);
        char cmd[512];
        snprintf(cmd, sizeof cmd, "mkdir -p '%s'", fhomeconf);
        CHECK(system(cmd) == 0, "建 HOME 配置目录");
        snprintf(fcfg, sizeof fcfg, "%s/env.ini", dir);
        snprintf(fdocs, sizeof fdocs, "%s/docs.ini", dir);
        snprintf(fhome, sizeof fhome, "%s/Library/Application Support/Raynex/coop.ini", home);
        const char *saved_home = getenv("HOME");
        char home_saved[256] = "";
        if (saved_home) snprintf(home_saved, sizeof home_saved, "%s", saved_home);
        setenv("HOME", home, 1);
        unsetenv("S2A_COOP_CONFIG"); unsetenv("S2A_COOP_PEER"); unsetenv("S2A_COOP_CODE"); unsetenv("S2A_COOP_NAME");
        const char *v;
        char src[300];
        CHECK(s2a_coop_config_resolve(&c, NULL, src, sizeof src) == 0 && !c.peer[0], "无配置 → 不解启");

        FILE *f = fopen(fcfg, "w");
        fputs("enabled=1\npeer=10.0.0.2:47000\ncode=abc\nname=Test\n", f);
        fclose(f);
        setenv("S2A_COOP_CONFIG", fcfg, 1);
        CHECK(s2a_coop_config_resolve(&c, fdocs, src, sizeof src) == 1 && !strcmp(c.peer, "10.0.0.2:47000") &&
              !strcmp(c.code, "abc") && !strcmp(src, fcfg), "S2A_COOP_CONFIG 优先");
        setenv("S2A_COOP_PEER", "10.0.0.9:47001", 1);
        unsetenv("S2A_COOP_CODE");
        setenv("S2A_COOP_NAME", "EnvName", 1);
        CHECK(s2a_coop_config_resolve(&c, fdocs, src, sizeof src) == 1 && !strcmp(c.peer, "10.0.0.9:47001") &&
              !strcmp(c.code, "abc") && !strcmp(c.name, "EnvName"), "环境值覆盖文件");
        unsetenv("S2A_COOP_PEER"); unsetenv("S2A_COOP_NAME");

        f = fopen(fcfg, "w");
        fputs("enabled=1\npeer=10.0.0.2:47000\ncode=abc\nactions=0\navatar=0\npvp=0\nworld=0\n", f);
        fclose(f);
        CHECK(s2a_coop_config_resolve(&c, fdocs, src, sizeof src) == 1 && c.actions == 0 && c.avatar == 0 &&
              c.pvp == 0 && c.world == 0, "R3 开关随配置解析保留");
        f = fopen(fcfg, "w");
        fputs("enabled=0\npeer=10.0.0.2:47000\ncode=abc\n", f);
        fclose(f);
        CHECK(s2a_coop_config_resolve(&c, fdocs, src, sizeof src) == 0, "enabled=0 → 不启动");
        setenv("S2A_COOP_PEER", "10.0.0.9:47001", 1);
        CHECK(s2a_coop_config_resolve(&c, fdocs, src, sizeof src) == 1, "enabled=0 但显式环境 PEER → 启动");
        unsetenv("S2A_COOP_PEER");

        // 显式 S2A_COOP_CONFIG 指向不存在/不可读文件：视为未配置，不回退 docs/HOME（普通启动不读全局配置）
        f = fopen(fdocs, "w");
        fputs("enabled=1\npeer=10.0.0.3:47000\ncode=xyz\n", f);
        fclose(f);
        f = fopen(fhome, "w");
        fputs("enabled=1\npeer=10.0.0.4:47000\ncode=homesrc\n", f);
        fclose(f);
        char fmissing[400];
        snprintf(fmissing, sizeof fmissing, "%s/no-such.ini", dir);
        setenv("S2A_COOP_CONFIG", fmissing, 1);
        CHECK(s2a_coop_config_resolve(&c, fdocs, src, sizeof src) == 0 && !c.peer[0] && !src[0],
              "显式 S2A_COOP_CONFIG 不可读 → 不启动且不回退 docs/HOME");
        unlink(fhome);

        setenv("S2A_COOP_PEER", "127.0.0.1", 1);
        setenv("S2A_COOP_CODE", "example", 1);
        CHECK(s2a_coop_config_resolve(&c, NULL, src, sizeof src) == 1 && c.avatar && c.actions && c.world &&
              c.pvp && c.story && c.lwhits && !c.inv && !c.revive, "只用环境变量加入时仍有默认玩法");
        CHECK(s2a_coop_config_get(NULL, &c, NULL, 0) && !strcmp(c.peer, "127.0.0.1"), "首局读取配置");
        unsetenv("S2A_COOP_PEER");
        unsetenv("S2A_COOP_CODE");
        CHECK(s2a_coop_config_get(NULL, &c, NULL, 0) && !strcmp(c.peer, "127.0.0.1"), "局内配置不随环境变化");
        s2a_coop_config_reset();
        CHECK(!s2a_coop_config_get(NULL, &c, NULL, 0) && !c.peer[0] && !c.code[0], "重装后不沿用旧房间");
        unsetenv("S2A_COOP_CONFIG");
        CHECK(s2a_coop_config_resolve(&c, fdocs, src, sizeof src) == 1 && !strcmp(c.peer, "10.0.0.3:47000") &&
              !strcmp(src, fdocs), "文档根 coop.ini 次优先");
        unlink(fdocs);
        f = fopen(fhome, "w");
        fputs("enabled=1\npeer=10.0.0.4:47000\ncode=homesrc\n", f);
        fclose(f);
        CHECK(s2a_coop_config_resolve(&c, fdocs, src, sizeof src) == 1 && !strcmp(c.peer, "10.0.0.4:47000") &&
              !strcmp(src, fhome), "HOME 私有 coop.ini 兜底");
        f = fopen(fhome, "w");
        fputs("enabled=1\npeer=10.0.0.4:47000\n", f);
        fclose(f);
        CHECK(s2a_coop_config_resolve(&c, fdocs, src, sizeof src) == 0, "缺房间码 → 不启动");
        unlink(fhome); unlink(fcfg);
        if (home_saved[0]) setenv("HOME", home_saved, 1);
        unsetenv("S2A_COOP_CONFIG"); unsetenv("S2A_COOP_PEER"); unsetenv("S2A_COOP_CODE"); unsetenv("S2A_COOP_NAME");
        (void)v;
        snprintf(cmd, sizeof cmd, "rm -rf '%s'", dir);
        (void)system(cmd);
    }

    if (fails) { printf("✗ t_s2a_coop_config：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_coop_config\n");
    return 0;
}

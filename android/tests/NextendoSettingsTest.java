// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
package com.hrids.android;

import java.io.File;
import java.io.IOException;
import java.nio.file.Files;
import java.security.SecureRandom;

/** 纯策略单测：RFC 7636 向量、授权地址、nextendo.json 读写（与 C# 同一份字段）。 */
public final class NextendoSettingsTest {
    private static void check(boolean condition, String why) {
        if (!condition) throw new AssertionError(why);
    }

    private static void settingsTransactions() throws IOException {
        File dir = Files.createTempDirectory("nextendo-settings").toFile();
        File file = new File(dir, "account.json");
        try {
            NextendoSettings.State first = NextendoSettings.read(file);
            NextendoSettings.State account = new NextendoSettings.State();
            account.pid = 42;
            account.nexToken = "synthetic";
            NextendoSettings.State linked = NextendoSettings.signIn(file, account);
            check(linked.enabled && linked.generation == 1, "login enables persisted account");
            linked.onlineBlocked = true;
            Files.writeString(file.toPath(), linked.toJson());
            NextendoSettings.setEnabled(file, false);
            NextendoSettings.State latest = NextendoSettings.read(file);
            check(latest.linked() && !latest.enabled && latest.onlineBlocked && latest.generation == 1,
                "switch must preserve service fields");
            try {
                NextendoSettings.signOut(file, first);
                throw new AssertionError("stale sign-out should fail");
            } catch (IOException expected) {
                check(NextendoSettings.read(file).linked(), "stale window cannot clear a newer account");
            }
            NextendoSettings.State cleared = NextendoSettings.signOut(file, latest);
            check(!cleared.linked() && !cleared.enabled && cleared.generation == 2, "sign-out must persist");
            try {
                NextendoSettings.signIn(file, account);
                throw new AssertionError("late login should fail");
            } catch (IOException expected) {
                check(!NextendoSettings.read(file).linked(), "late callback cannot revive an account");
            }
            Files.delete(file.toPath());
            Files.createDirectory(file.toPath());
            try {
                NextendoSettings.setEnabled(file, true);
                throw new AssertionError("settings failure was hidden");
            } catch (IOException expected) {
                check(file.isDirectory(), "failed update leaves destination untouched");
            }
        } finally {
            Files.deleteIfExists(file.toPath());
            Files.deleteIfExists(new File(dir, "account.json.lock").toPath());
            Files.deleteIfExists(dir.toPath());
        }
    }

    public static void main(String[] args) throws Exception {
        if (args.length == 1) {
            File file = new File(args[0]);
            try (var mutex = new java.io.RandomAccessFile(file.getPath() + ".lock", "rw");
                 var lock = mutex.getChannel().lock(0, 1, false)) {
                System.out.println("locked");
                Thread.sleep(250);
            }
            for (int i = 0; i < 128; i++) {
                var state = NextendoSettings.setEnabled(file, i % 2 == 0);
                check(state.pid == 42 && state.generation == 2, "service account changed");
            }
            return;
        }
        settingsTransactions();
        // RFC 7636 Appendix B 的 S256 向量
        String verifier = "dBjftJeZ4CVP-mB92K27uhbUJU1p1r_wW1gFWFOEjXk";
        check("E9Melhoa2OwvFrEMTJguCHaoeK1t8URWbuGJSstw-cM".equals(NextendoSettings.codeChallenge(verifier)),
            "S256 challenge must match RFC 7636 vector");

        SecureRandom random = new SecureRandom();
        String generated = NextendoSettings.codeVerifier(random);
        check(generated.length() == 64, "verifier must be 64 chars (48 bytes base64url, unpadded)");
        check(generated.matches("[A-Za-z0-9_-]+"), "verifier must be URL-safe");

        String url = NextendoSettings.authorizeUrl(NextendoSettings.CLIENT_ID,
            "http://127.0.0.1:47823/callback", "abc", "state123");
        check(url.startsWith(NextendoSettings.API_BASE + "/api/oauth/authorize?"), "authorize base");
        check(url.contains("response_type=code"), "response_type");
        check(url.contains("client_id=" + NextendoSettings.CLIENT_ID), "client id");
        check(url.contains("scope=game.matchmaking%20identity"), "scope must request the game token");
        check(url.contains("code_challenge_method=S256"), "PKCE method");
        check(url.contains("redirect_uri=http%3A%2F%2F127.0.0.1%3A47823%2Fcallback"), "redirect encoded");

        NextendoSettings.State state = new NextendoSettings.State();
        state.enabled = true;
        state.pid = 1800065560L;
        state.username = "ben\"y\\x";
        state.friendCode = "SW-1";
        state.nexToken = "nx2.x";
        state.generation = 3;
        NextendoSettings.State back = NextendoSettings.State.parse(state.toJson());
        check(back.enabled && back.pid == state.pid && "nx2.x".equals(back.nexToken) && back.generation == 3,
            "round-trip keeps enabled / pid / nx2 / generation");
        check(back.username.equals(state.username), "quotes and backslashes round-trip");
        check(NextendoSettings.CLIENT_ID.equals(back.clientId), "default client id survives");

        NextendoSettings.State nulls = NextendoSettings.State.parse("{\"enabled\":false,\"clientId\":null,\"pid\":0}");
        check(!nulls.enabled && nulls.pid == 0 && NextendoSettings.CLIENT_ID.equals(nulls.clientId),
            "null clientId falls back to the built-in application");

        // C# 服务层写出来的那份（字段 camelCase、字符串可缺）
        NextendoSettings.State cs = NextendoSettings.State.parse("{\n  \"enabled\": true,\n  \"clientId\": \"nxc_x\",\n"
            + "  \"accessToken\": \"a\",\n  \"refreshToken\": \"r\",\n  \"nexToken\": \"nx2.y\",\n  \"pid\": 42,\n  \"generation\": 1\n}");
        check(cs.linked() && cs.pid == 42 && "nx2.y".equals(cs.nexToken), "C# written file parses");

        System.out.println("ok");
    }
}

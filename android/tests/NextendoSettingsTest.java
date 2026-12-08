// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
package org.s2arm.android;

import java.security.SecureRandom;

/** 纯策略单测：RFC 7636 向量、授权地址、nextendo.json 读写（与 C# 同一份字段）。 */
public final class NextendoSettingsTest {
    private static void check(boolean condition, String why) {
        if (!condition) throw new AssertionError(why);
    }

    public static void main(String[] args) {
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

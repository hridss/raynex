// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
package com.hrids.android;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.RandomAccessFile;
import java.nio.channels.FileLock;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.StandardCopyOption;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.security.SecureRandom;
import java.util.Base64;

/**
 * Nextendo 在线联机的纯策略：PKCE、授权地址、nextendo.json 读写。
 *
 * 玩家在启动器里登录一次，把令牌写进应用私有目录的 nextendo.json；:game 进程起宿主前经
 * NEXTENDO_CONFIG 指到同一份文件，服务层（services/S2A.Services/Online）读它并负责刷新 / 心跳。
 * 这里不碰网络、不碰 Android API，宿主单测直接编译运行。
 */
final class NextendoSettings {
    static final String CLIENT_ID = "nxc_j007IruuShJL";
    static final String API_BASE = "https://nextendo.network";
    static final String SERVER_HOST = "nex.nextendo.network";
    static final String NAT_HOST = "nat.nextendo.network";
    static final String SCOPE = "game.matchmaking identity";

    private NextendoSettings() {
    }

    private interface Change {
        void apply(State state) throws IOException;
    }

    static State read(File file) throws IOException {
        if (Files.notExists(file.toPath())) return new State();
        try {
            return State.parse(new String(Files.readAllBytes(file.toPath()), StandardCharsets.UTF_8));
        } catch (RuntimeException error) {
            throw new IOException("Unreadable Nextendo settings", error);
        }
    }

    // :game 和应用进程共用这把字节范围锁。锁文件不能随 JSON 一起被原子替换。
    private static synchronized State update(File file, Change change) throws IOException {
        try (RandomAccessFile mutex = new RandomAccessFile(file.getPath() + ".lock", "rw");
             FileLock lock = mutex.getChannel().lock(0, 1, false)) {
            if (!lock.isValid()) throw new IOException("Settings lock unavailable");
            State latest = read(file);
            change.apply(latest);
            Path temp = Files.createTempFile(file.getParentFile().toPath(), "nextendo-", ".tmp");
            try {
                try (FileOutputStream output = new FileOutputStream(temp.toFile())) {
                    output.write(latest.toJson().getBytes(StandardCharsets.UTF_8));
                    output.getFD().sync();
                }
                Files.move(temp, file.toPath(), StandardCopyOption.ATOMIC_MOVE, StandardCopyOption.REPLACE_EXISTING);
            } finally {
                Files.deleteIfExists(temp);
            }
            return latest;
        }
    }

    static State setEnabled(File file, boolean enabled) throws IOException {
        return update(file, latest -> latest.enabled = enabled);
    }

    static State signIn(File file, State account) throws IOException {
        return update(file, latest -> {
            if (latest.generation != account.generation || latest.linked() || !account.linked())
                throw new IOException("Account changed or incomplete");
            if (latest.enabled == account.enabled) latest.enabled = true;
            latest.pid = account.pid;
            latest.username = account.username;
            latest.friendCode = account.friendCode;
            latest.baasUserId = account.baasUserId;
            latest.accessToken = account.accessToken;
            latest.accessExpiry = account.accessExpiry;
            latest.refreshToken = account.refreshToken;
            latest.nexToken = account.nexToken;
            latest.nexExpiry = account.nexExpiry;
            latest.onlineBlocked = false;
            latest.generation++;
        });
    }

    static State signOut(File file, State displayed) throws IOException {
        return update(file, latest -> {
            if (latest.generation != displayed.generation || latest.pid != displayed.pid)
                throw new IOException("Account changed");
            // 返回刚刚清除的会话供调用方撤销，不能沿用弹窗打开时的旧刷新令牌。
            displayed.refreshToken = latest.refreshToken;
            latest.accessToken = latest.refreshToken = latest.nexToken = null;
            latest.accessExpiry = latest.nexExpiry = null;
            latest.username = latest.friendCode = latest.baasUserId = null;
            latest.pid = 0;
            latest.onlineBlocked = false;
            latest.generation++;
        });
    }

    static String codeVerifier(SecureRandom random) {
        byte[] bytes = new byte[48];
        random.nextBytes(bytes);
        return base64Url(bytes);
    }

    static String codeChallenge(String verifier) {
        try {
            MessageDigest digest = MessageDigest.getInstance("SHA-256");
            return base64Url(digest.digest(verifier.getBytes(StandardCharsets.US_ASCII)));
        } catch (NoSuchAlgorithmException error) {
            throw new IllegalStateException("SHA-256 unavailable", error);
        }
    }

    static String authorizeUrl(String clientId, String redirectUri, String challenge, String state) {
        return API_BASE + "/api/oauth/authorize?response_type=code"
            + "&client_id=" + urlEncode(clientId)
            + "&redirect_uri=" + urlEncode(redirectUri)
            + "&scope=" + urlEncode(SCOPE)
            + "&state=" + urlEncode(state)
            + "&code_challenge=" + urlEncode(challenge)
            + "&code_challenge_method=S256";
    }

    static String urlEncode(String value) {
        try {
            return java.net.URLEncoder.encode(value == null ? "" : value, "UTF-8").replace("+", "%20");
        } catch (java.io.UnsupportedEncodingException error) {
            throw new IllegalStateException("UTF-8 unavailable", error);
        }
    }

    static String base64Url(byte[] data) {
        return Base64.getUrlEncoder().withoutPadding().encodeToString(data);
    }

    /** 与 C# NextendoConfig 同一份字段（camelCase）；玩家手改过的大小写按原样保留。 */
    static final class State {
        boolean enabled;
        String clientId = CLIENT_ID;
        String apiBase = API_BASE;
        String serverHost = SERVER_HOST;
        String natHost = NAT_HOST;
        String accessToken;
        String refreshToken;
        String accessExpiry;
        String nexToken;
        String nexExpiry;
        long pid;
        String username;
        String friendCode;
        String baasUserId;
        boolean onlineBlocked;
        long generation;

        boolean linked() {
            return pid != 0 && nexToken != null && !nexToken.isEmpty();
        }

        String toJson() {
            StringBuilder out = new StringBuilder();
            out.append("{\n");
            out.append("  \"enabled\": ").append(enabled).append(",\n");
            appendString(out, "clientId", clientId, true);
            appendString(out, "apiBase", apiBase, true);
            appendString(out, "serverHost", serverHost, true);
            appendString(out, "natHost", natHost, true);
            appendString(out, "accessToken", accessToken, true);
            appendString(out, "refreshToken", refreshToken, true);
            appendString(out, "accessExpiry", accessExpiry, true);
            appendString(out, "nexToken", nexToken, true);
            appendString(out, "nexExpiry", nexExpiry, true);
            out.append("  \"pid\": ").append(pid).append(",\n");
            appendString(out, "username", username, true);
            appendString(out, "friendCode", friendCode, true);
            appendString(out, "baasUserId", baasUserId, true);
            out.append("  \"onlineBlocked\": ").append(onlineBlocked).append(",\n");
            out.append("  \"generation\": ").append(generation).append("\n");
            out.append("}\n");
            return out.toString();
        }

        static State parse(String json) {
            State state = new State();

            if (json == null) {
                return state;
            }

            Reader reader = new Reader(json);
            reader.beginObject();

            while (reader.hasNext()) {
                String key = reader.nextName();
                switch (key) {
                    case "enabled": state.enabled = reader.nextBoolean(); break;
                    case "onlineBlocked": state.onlineBlocked = reader.nextBoolean(); break;
                    case "pid": state.pid = reader.nextLong(); break;
                    case "generation": state.generation = reader.nextLong(); break;
                    case "clientId": state.clientId = reader.nextNullableString(state.clientId); break;
                    case "apiBase": state.apiBase = reader.nextNullableString(state.apiBase); break;
                    case "serverHost": state.serverHost = reader.nextNullableString(state.serverHost); break;
                    case "natHost": state.natHost = reader.nextNullableString(state.natHost); break;
                    case "accessToken": state.accessToken = reader.nextNullableString(null); break;
                    case "refreshToken": state.refreshToken = reader.nextNullableString(null); break;
                    case "accessExpiry": state.accessExpiry = reader.nextNullableString(null); break;
                    case "nexToken": state.nexToken = reader.nextNullableString(null); break;
                    case "nexExpiry": state.nexExpiry = reader.nextNullableString(null); break;
                    case "username": state.username = reader.nextNullableString(null); break;
                    case "friendCode": state.friendCode = reader.nextNullableString(null); break;
                    case "baasUserId": state.baasUserId = reader.nextNullableString(null); break;
                    default: reader.skipValue(); break;
                }
            }

            reader.endObject();
            return state;
        }
    }

    private static void appendString(StringBuilder out, String name, String value, boolean comma) {
        out.append("  \"").append(name).append("\": ");
        if (value == null) {
            out.append("null");
        } else {
            out.append('"');
            for (int i = 0; i < value.length(); i++) {
                char c = value.charAt(i);
                switch (c) {
                    case '"': out.append("\\\""); break;
                    case '\\': out.append("\\\\"); break;
                    case '\n': out.append("\\n"); break;
                    case '\r': out.append("\\r"); break;
                    case '\t': out.append("\\t"); break;
                    default:
                        if (c < 0x20) out.append(String.format("\\u%04x", (int) c));
                        else out.append(c);
                }
            }
            out.append('"');
        }
        if (comma) out.append(',');
        out.append('\n');
    }

    /** 只读我们自己的扁平 JSON 文件：字符串 / 数字 / true / false / null。 */
    private static final class Reader {
        private final String text;
        private int offset;

        Reader(String text) {
            this.text = text;
        }

        void beginObject() {
            skipWhitespace();
            expect('{');
        }

        void endObject() {
            skipWhitespace();
            expect('}');
        }

        boolean hasNext() {
            skipWhitespace();
            if (peek() == '}') return false;
            if (peek() == ',') { offset++; skipWhitespace(); }
            return true;
        }

        String nextName() {
            skipWhitespace();
            String name = readString();
            skipWhitespace();
            expect(':');
            return name;
        }

        boolean nextBoolean() {
            skipWhitespace();
            if (text.startsWith("true", offset)) { offset += 4; return true; }
            if (text.startsWith("false", offset)) { offset += 5; return false; }
            throw new IllegalArgumentException("expected boolean at " + offset);
        }

        long nextLong() {
            skipWhitespace();
            int start = offset;
            while (offset < text.length() && (text.charAt(offset) == '-' || text.charAt(offset) == '+' || Character.isDigit(text.charAt(offset)))) {
                offset++;
            }
            if (start == offset) throw new IllegalArgumentException("expected number at " + offset);
            return Long.parseLong(text.substring(start, offset));
        }

        String nextNullableString(String fallback) {
            skipWhitespace();
            if (text.startsWith("null", offset)) { offset += 4; return fallback; }
            return readString();
        }

        void skipValue() {
            skipWhitespace();
            if (peek() == '"') { readString(); return; }
            if (text.startsWith("true", offset)) { offset += 4; return; }
            if (text.startsWith("false", offset)) { offset += 5; return; }
            if (text.startsWith("null", offset)) { offset += 4; return; }
            nextLong();
        }

        private char peek() {
            return offset < text.length() ? text.charAt(offset) : '\0';
        }

        private void expect(char wanted) {
            if (peek() != wanted) throw new IllegalArgumentException("expected '" + wanted + "' at " + offset);
            offset++;
        }

        private String readString() {
            expect('"');
            StringBuilder value = new StringBuilder();
            while (offset < text.length()) {
                char c = text.charAt(offset++);
                if (c == '"') return value.toString();
                if (c == '\\') {
                    if (offset >= text.length()) break;
                    char escaped = text.charAt(offset++);
                    switch (escaped) {
                        case '"': value.append('"'); break;
                        case '\\': value.append('\\'); break;
                        case '/': value.append('/'); break;
                        case 'n': value.append('\n'); break;
                        case 'r': value.append('\r'); break;
                        case 't': value.append('\t'); break;
                        case 'b': value.append('\b'); break;
                        case 'f': value.append('\f'); break;
                        case 'u':
                            if (offset + 4 > text.length()) throw new IllegalArgumentException("truncated unicode escape");
                            value.append((char) Integer.parseInt(text.substring(offset, offset + 4), 16));
                            offset += 4;
                            break;
                        default: throw new IllegalArgumentException("bad escape at " + offset);
                    }
                } else {
                    value.append(c);
                }
            }
            throw new IllegalArgumentException("unterminated string");
        }

        private void skipWhitespace() {
            while (offset < text.length()) {
                char c = text.charAt(offset);
                if (c == ' ' || c == '\n' || c == '\r' || c == '\t') offset++;
                else break;
            }
        }
    }
}

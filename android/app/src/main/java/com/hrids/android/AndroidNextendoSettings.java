// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
package com.hrids.android;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Context;
import android.content.Intent;
import android.net.Uri;
import android.system.ErrnoException;
import android.system.Os;
import android.util.Log;
import android.widget.Button;
import android.widget.CheckBox;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import org.json.JSONException;
import org.json.JSONObject;

import java.io.BufferedReader;
import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.InetAddress;
import java.net.ServerSocket;
import java.net.Socket;
import java.net.URL;
import java.nio.charset.StandardCharsets;
import java.security.SecureRandom;
import java.time.Instant;

/**
 * 游戏库「在线联机 (Nextendo)…」：登录 / 退出 / 账号展示。
 *
 * 登录是 OAuth 2.0 PKCE 公开客户端（无 secret）：本地 127.0.0.1 回环监听 + 系统浏览器授权，
 * 换到 access / refresh / nx2 后写进应用私有目录的 nextendo.json。:game 进程起宿主前由
 * {@link #apply} 把 NEXTENDO_CONFIG 指到同一份文件；服务层负责游戏内刷新令牌与心跳。
 * 一次只服务一个进程的登录；运行中的游戏不会热加载新账号，完全退出 App 再起局生效。
 */
final class AndroidNextendoSettings {
    private static final String LOG_TAG = "S2Arm";
    private static boolean applied;

    private static File file(Context context) {
        return new File(context.getFilesDir(), "nextendo.json");
    }

    /** :game 进程起宿主前调一次：服务层按 NEXTENDO_CONFIG 读同一份登录快照。 */
    static synchronized void apply(Context context) {
        if (applied) return;
        try {
            Os.setenv("NEXTENDO_CONFIG", file(context).getAbsolutePath(), true);
        } catch (ErrnoException error) {
            Log.w(LOG_TAG, "Cannot set NEXTENDO_CONFIG", error);
        }
        applied = true;
    }

    static void show(Activity activity) {
        LinearLayout content = new LinearLayout(activity);
        content.setOrientation(LinearLayout.VERTICAL);
        int pad = Math.round(16 * activity.getResources().getDisplayMetrics().density);
        content.setPadding(pad, pad, pad, pad);

        TextView help = new TextView(activity);
        help.setText(R.string.nextendo_help);
        content.addView(help);

        TextView status = new TextView(activity);
        status.setPadding(0, pad, 0, pad);
        content.addView(status);

        CheckBox enable = new CheckBox(activity);
        enable.setText(R.string.nextendo_enable);
        content.addView(enable);

        Button signIn = new Button(activity);
        signIn.setText(R.string.nextendo_sign_in);
        content.addView(signIn);

        Button signOut = new Button(activity);
        signOut.setText(R.string.nextendo_sign_out);
        content.addView(signOut);

        ScrollView scroll = new ScrollView(activity);
        scroll.addView(content);

        AlertDialog dialog = new AlertDialog.Builder(activity)
            .setTitle(R.string.nextendo_settings)
            .setView(scroll)
            .setPositiveButton(android.R.string.ok, null)
            .create();

        new Panel(activity, status, signIn, signOut, enable);
        dialog.show();
    }

    private static final class Panel {
        final Activity activity;
        final TextView status;
        final Button signIn;
        final Button signOut;
        final CheckBox enable;
        NextendoSettings.State shown;
        boolean rendering;

        Panel(Activity activity, TextView status, Button signIn, Button signOut, CheckBox enable) {
            this.activity = activity;
            this.status = status;
            this.signIn = signIn;
            this.signOut = signOut;
            this.enable = enable;
            enable.setOnCheckedChangeListener((button, checked) -> {
                if (rendering) return;
                busy();
                new Thread(() -> {
                    try {
                        NextendoSettings.setEnabled(file(activity), checked);
                        finish(null);
                    } catch (IOException failure) {
                        finish(activity.getString(R.string.nextendo_save_error));
                    }
                }, "nextendo-switch").start();
            });
            signIn.setOnClickListener(view -> signIn(this, NextendoSettings.State.parse(shown.toJson())));
            signOut.setOnClickListener(view -> signOut(this, NextendoSettings.State.parse(shown.toJson())));
            render(null);
        }

        void busy() {
            enable.setEnabled(false);
            signIn.setEnabled(false);
            signOut.setEnabled(false);
        }

        void finish(String message) {
            activity.runOnUiThread(() -> render(message));
        }

        void render(String message) {
            if (activity.isDestroyed() || activity.isFinishing()) return;
            try {
                shown = NextendoSettings.read(file(activity));
            } catch (IOException failure) {
                if (shown == null) shown = new NextendoSettings.State();
                message = activity.getString(R.string.nextendo_save_error);
            }
            rendering = true;
            enable.setChecked(shown.enabled);
            rendering = false;
            enable.setEnabled(true);
            signIn.setEnabled(!shown.linked());
            signOut.setEnabled(shown.linked());
            status.setText(message == null ? statusText(activity, shown) : message);
        }
    }

    private static String statusText(Activity activity, NextendoSettings.State state) {
        if (state.linked()) {
            String name = state.username == null || state.username.isEmpty() ? "?" : state.username;
            String friend = state.friendCode == null || state.friendCode.isEmpty() ? "?" : state.friendCode;
            return activity.getString(R.string.nextendo_status_signed_in, name, friend);
        }
        return activity.getString(R.string.nextendo_status_signed_out);
    }

    private static void signIn(Panel panel, NextendoSettings.State state) {
        Activity activity = panel.activity;
        panel.status.setText(R.string.nextendo_waiting);
        panel.busy();
        // 切到浏览器后进程会进入后台；冻结/回收后回环回调就没人接。登录期间用前台服务保活。
        NextendoSignInService.start(activity);

        new Thread(() -> {
            ServerSocket server = null;
            String error = null;

            try {
                SecureRandom random = new SecureRandom();
                String verifier = NextendoSettings.codeVerifier(random);
                String challenge = NextendoSettings.codeChallenge(verifier);
                byte[] stateBytes = new byte[24];
                random.nextBytes(stateBytes);
                String expectedState = NextendoSettings.base64Url(stateBytes);

                server = new ServerSocket(0, 1, InetAddress.getByName("127.0.0.1"));
                int port = server.getLocalPort();
                String redirect = "http://127.0.0.1:" + port + "/callback";
                String url = NextendoSettings.authorizeUrl(state.clientId, redirect, challenge, expectedState);
                Log.i(LOG_TAG, "Nextendo sign-in waiting on 127.0.0.1:" + port);

                activity.runOnUiThread(() -> activity.startActivity(new Intent(Intent.ACTION_VIEW, Uri.parse(url))));

                server.setSoTimeout(300000);
                String code = accept(server, expectedState);

                if (code == null) {
                    throw new IOException("authorization was not completed");
                }
                Log.i(LOG_TAG, "Nextendo sign-in callback received");

                String[] tokens = exchange(state.clientId, code, redirect, verifier);
                state.accessToken = tokens[0];
                state.refreshToken = tokens[1];
                state.accessExpiry = tokens[2];

                JSONObject nex = getJson(NextendoSettings.API_BASE + "/api/nex-token", state.accessToken, state.clientId, null);
                state.nexToken = nex.optString("nex_token", "");
                if (state.nexToken.isEmpty()) {
                    throw new IOException("no game token in the answer");
                }
                state.pid = nex.optLong("pid", 0);
                state.username = nex.optString("username", state.username);
                state.friendCode = nex.optString("friend_code", state.friendCode);
                state.nexExpiry = expiry(nex.optLong("expires_in", 86400));

                JSONObject me = getJson(NextendoSettings.API_BASE + "/api/me", state.accessToken, null, null);
                JSONObject account = me.optJSONObject("account");
                if (account != null) {
                    state.username = account.optString("username", state.username);
                    state.friendCode = account.optString("friend_code", state.friendCode);
                    state.baasUserId = account.optString("nsa", me.optString("nsa", state.baasUserId));
                    if (state.pid == 0) state.pid = account.optLong("pid", 0);
                }

                try {
                    NextendoSettings.signIn(file(activity), state);
                } catch (IOException failure) {
                    error = activity.getString(R.string.nextendo_save_error);
                }
            } catch (java.net.SocketTimeoutException timeout) {
                error = activity.getString(R.string.nextendo_error, activity.getString(R.string.nextendo_error_timeout));
                Log.w(LOG_TAG, "Nextendo sign-in timed out waiting for the loopback callback");
            } catch (Exception exception) {
                error = activity.getString(R.string.nextendo_error, exception.getClass().getSimpleName());
                Log.w(LOG_TAG, "Nextendo sign-in failed: " + exception.getClass().getSimpleName());
            } finally {
                NextendoSignInService.stop(activity.getApplicationContext());
                try {
                    if (server != null) server.close();
                } catch (IOException ignored) {
                }
            }

            panel.finish(error);
        }, "nextendo-sign-in").start();
    }

    private static void signOut(Panel panel, NextendoSettings.State state) {
        Activity activity = panel.activity;
        panel.busy();
        new Thread(() -> {
            try {
                NextendoSettings.signOut(file(activity), state);
            } catch (IOException failure) {
                panel.finish(activity.getString(R.string.nextendo_save_error));
                return;
            }
            panel.finish(activity.getString(R.string.nextendo_signed_out));
            try {
                if (state.refreshToken != null && !state.refreshToken.isEmpty()) {
                    getJson(NextendoSettings.API_BASE + "/api/oauth/revoke", null, state.clientId,
                        "token=" + NextendoSettings.urlEncode(state.refreshToken));
                }
            } catch (Exception exception) {
                Log.w(LOG_TAG, "Nextendo remote revoke failed: " + exception.getClass().getSimpleName());
            }
        }, "nextendo-sign-out").start();
    }

    /** 等一次回环回调；校验 state，回应浏览器。返回授权码（失败为 null）。 */
    private static String accept(ServerSocket server, String expectedState) throws IOException {
        try (Socket socket = server.accept()) {
            socket.setSoTimeout(10000);

            BufferedReader reader = new BufferedReader(new InputStreamReader(socket.getInputStream(), StandardCharsets.US_ASCII));
            String request = reader.readLine();
            String header;
            do {
                header = reader.readLine();
            } while (header != null && !header.isEmpty());

            String code = null;
            String error = null;
            boolean stateOk = false;

            if (request != null) {
                int question = request.indexOf('?');

                if (question >= 0) {
                    int space = request.indexOf(' ', question);
                    String query = space > question ? request.substring(question + 1, space) : request.substring(question + 1);

                    for (String pair : query.split("&")) {
                        if (pair.isEmpty()) continue;
                        int equals = pair.indexOf('=');
                        String key = equals < 0 ? pair : pair.substring(0, equals);
                        String value = equals < 0 ? "" : Uri.decode(pair.substring(equals + 1));

                        switch (key) {
                            case "code": code = value; break;
                            case "error": error = value; break;
                            case "state": stateOk = value.equals(expectedState); break;
                            default: break;
                        }
                    }
                }
            }

            boolean ok = stateOk && error == null && code != null;
            byte[] body = (ok
                ? "<!doctype html><meta charset=utf-8><title>Nextendo</title><p>已收到授权，请回到 Raynex 查看登录结果。"
                : "<!doctype html><meta charset=utf-8><title>Nextendo</title><p>登录没有完成，请回到 Raynex 重试。")
                .getBytes(StandardCharsets.UTF_8);

            String head = "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\n"
                + "Content-Length: " + body.length + "\r\nConnection: close\r\n\r\n";

            OutputStream out = socket.getOutputStream();
            out.write(head.getBytes(StandardCharsets.US_ASCII));
            out.write(body);
            out.flush();

            return ok ? code : null;
        }
    }

    /** POST /api/oauth/token：code → access、refresh、有效期。 */
    private static String[] exchange(String clientId, String code, String redirect, String verifier) throws IOException {
        String form = "grant_type=authorization_code"
            + "&code=" + NextendoSettings.urlEncode(code)
            + "&redirect_uri=" + NextendoSettings.urlEncode(redirect)
            + "&client_id=" + NextendoSettings.urlEncode(clientId)
            + "&code_verifier=" + NextendoSettings.urlEncode(verifier);

        JSONObject answer = getJson(NextendoSettings.API_BASE + "/api/oauth/token", null, clientId, form);
        String access = answer.optString("access_token", "");
        String refresh = answer.optString("refresh_token", "");

        if (access.isEmpty() || refresh.isEmpty()) {
            throw new IOException("token answer has no access_token / refresh_token");
        }

        return new String[] {access, refresh, expiry(answer.optLong("expires_in", 3600))};
    }

    private static String expiry(long seconds) {
        return Instant.now().plusSeconds(seconds).toString();
    }

    private static JSONObject getJson(String url, String bearer, String clientId, String form) throws IOException {
        HttpURLConnection connection = (HttpURLConnection) new URL(url).openConnection();
        connection.setConnectTimeout(15000);
        connection.setReadTimeout(15000);

        if (bearer != null) {
            connection.setRequestProperty("Authorization", "Bearer " + bearer);
        }
        if (clientId != null) {
            connection.setRequestProperty("X-Nextendo-Client-Id", clientId);
        }
        if (form != null) {
            connection.setRequestMethod("POST");
            connection.setDoOutput(true);
            connection.setRequestProperty("Content-Type", "application/x-www-form-urlencoded");
            try (OutputStream out = connection.getOutputStream()) {
                out.write(form.getBytes(StandardCharsets.UTF_8));
            }
        }

        int status = connection.getResponseCode();
        InputStream stream = status >= 400 ? connection.getErrorStream() : connection.getInputStream();
        String body = read(stream);

        if (status >= 400) {
            throw new IOException("HTTP " + status + (body.isEmpty() ? "" : ": " + body));
        }

        try {
            return new JSONObject(body);
        } catch (JSONException error) {
            throw new IOException("invalid JSON answer", error);
        }
    }

    private static String read(InputStream stream) throws IOException {
        if (stream == null) return "";
        StringBuilder text = new StringBuilder();
        try (BufferedReader reader = new BufferedReader(new InputStreamReader(stream, StandardCharsets.UTF_8))) {
            String line;
            while ((line = reader.readLine()) != null) {
                text.append(line);
            }
        }
        return text.toString();
    }

}

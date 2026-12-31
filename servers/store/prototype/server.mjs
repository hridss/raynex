#!/usr/bin/env node
// Raynex 分发服务端原型：只实现公开只读路由，内容全部来自目录（RAYNEX_CONTENT）。
// 设计见 docs/设计_分发服务端.md §12。不建库、不签名、不管理；只用来验证契约与启动器互通。
import { createServer } from "node:http";
import { createReadStream, statSync } from "node:fs";
import { readFile, stat } from "node:fs/promises";
import { extname, join, normalize, sep } from "node:path";

const PORT = Number(process.env.RAYNEX_PORT || 8787);
const HOST = process.env.RAYNEX_HOST || "127.0.0.1";
const CONTENT = process.env.RAYNEX_CONTENT || join(import.meta.dirname, "content");

const TYPES = {
  ".json": "application/json; charset=utf-8",
  ".sig": "application/octet-stream",
  ".jpg": "image/jpeg",
  ".png": "image/png",
};

function send(res, status, body, type = "application/json; charset=utf-8", extra = {}) {
  const raw = typeof body === "string" || Buffer.isBuffer(body) ? body : JSON.stringify(body);
  res.writeHead(status, { "Content-Type": type, "Cache-Control": "no-store", ...extra });
  res.end(raw);
}

function fail(res, status, code, message) {
  send(res, status, { schema: 1, error: { code, message, detail: "" } });
}

async function json(rel) {
  return JSON.parse(await readFile(join(CONTENT, rel), "utf8"));
}

function inside(base, rel) {
  const path = normalize(join(base, rel));
  return path === base || path.startsWith(base + sep) ? path : null;
}

function parseRange(header, size) {
  const match = /^bytes=(\d*)-(\d*)$/.exec(header || "");
  if (!match) return null;
  const [, a, b] = match;
  const start = a === "" ? size - Number(b) : Number(a);
  const end = a === "" ? size - 1 : b === "" ? size - 1 : Math.min(Number(b), size - 1);
  if (start < 0 || start > end || start >= size) return false;
  return { start, end };
}

async function serveFile(req, res, rel) {
  const path = inside(CONTENT, join("blobs", rel));
  if (!path) return fail(res, 400, "bad_path", "路径不合法。");
  let st;
  try {
    st = await stat(path);
  } catch {
    return fail(res, 404, "file_not_found", "文件不存在。");
  }
  const type = TYPES[extname(path)] || "application/octet-stream";
  const range = parseRange(req.headers.range, st.size);
  if (range === false) {
    return send(res, 416, "", type, { "Content-Range": `bytes */${st.size}` });
  }
  if (range) {
    res.writeHead(206, {
      "Content-Type": type,
      "Content-Length": range.end - range.start + 1,
      "Content-Range": `bytes ${range.start}-${range.end}/${st.size}`,
      "Accept-Ranges": "bytes",
    });
    if (req.method === "HEAD") return res.end();
    return createReadStream(path, { start: range.start, end: range.end }).pipe(res);
  }
  res.writeHead(200, { "Content-Type": type, "Content-Length": st.size, "Accept-Ranges": "bytes" });
  if (req.method === "HEAD") return res.end();
  createReadStream(path).pipe(res);
}

const ASSETS = { mac: "S2Arm-mac-arm64.dmg", windows: "S2Arm-windows-x64.zip" };

async function latest(req, res, query) {
  const platform = query.get("platform");
  if (!ASSETS[platform]) return fail(res, 400, "bad_platform", "platform 只能是 mac 或 windows。");
  let manifest;
  try {
    manifest = await json("update/latest.json");
  } catch {
    return fail(res, 404, "update_unavailable", "没有可用的版本清单。");
  }
  const wanted = manifest.files?.[ASSETS[platform]];
  if (!wanted) return send(res, 200, { available: false });
  send(res, 200, {
    available: true,
    version: manifest.version,
    size: wanted.size,
    sha256: wanted.sha256,
    asset: `/dl/${ASSETS[platform]}`,
    assetName: ASSETS[platform],
    ...(manifest.notes ? { notes: manifest.notes } : {}),
  });
}

async function notices(req, res, query) {
  let data;
  try {
    data = await json("notices.json");
  } catch {
    return fail(res, 404, "notices_unavailable", "没有公告。");
  }
  const platform = query.get("platform");
  const rows = Array.isArray(data.messages) ? data.messages : [];
  const messages = rows.filter((row) => row && (row.platforms == null || (platform && row.platforms.includes(platform))));
  send(res, 200, { schema: 1, messages });
}

async function games(req, res) {
  let rows;
  try {
    rows = await json("store/games.json");
  } catch {
    return fail(res, 404, "store_unavailable", "商店目录不可用。");
  }
  send(res, 200, { schema: 1, page: 1, pageSize: rows.length, total: rows.length, items: rows });
}

function slugOf(path) {
  const match = /^\/api\/v1\/store\/games\/([a-z0-9-]{1,64})$/.exec(path);
  return match ? match[1] : null;
}

const server = createServer(async (req, res) => {
  const url = new URL(req.url, "http://localhost");
  const path = url.pathname;
  const query = url.searchParams;
  try {
    if (req.method !== "GET" && req.method !== "HEAD") return fail(res, 405, "method_not_allowed", "只读接口。");
    if (path === "/healthz") return send(res, 200, { db: "n/a", blobs: "ok", signer: "n/a", jobs: "n/a", disk: "ok" });
    if (path === "/api/v1/update/latest") return await latest(req, res, query);
    if (path === "/update/latest.json" || path === "/update/latest.json.sig") {
      return await serveFile(req, res, path.replace("/update/", "update/"));
    }
    if (path === "/api/v1/notices") return await notices(req, res, query);
    if (path === "/api/v1/store/games") return await games(req, res);
    const slug = slugOf(path);
    if (slug) {
      const rows = await json("store/games.json").catch(() => []);
      const found = rows.find((row) => row.slug === slug);
      return found ? send(res, 200, found) : fail(res, 404, "game_not_found", "找不到这款游戏。");
    }
    if (path.startsWith("/dl/")) return await serveFile(req, res, path.slice(4));
    return fail(res, 404, "not_found", "没有这个接口。");
  } catch (error) {
    fail(res, 500, "internal", "服务器内部错误。");
    console.error(error);
  }
});

server.listen(PORT, HOST, () => console.log(`raynex-prototype http://${HOST}:${PORT} 内容目录 ${CONTENT}`));

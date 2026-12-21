package com.hrids.android;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;

/**
 * 两件套导入的 App 侧（TwoFileImport + GameInstall.linkImage + GamePack / BootContract / GameFingerprint 的 game.img 布局），
 * 宿主 JDK 真跑安装事务；原生解开一步（s2a_s2arm_stage，宿主 C 单测 raynex_stage_test.c 另测）换成假的：按 .s2arm 里写的码回结果，
 * 码是 ok 时把一个两件套布局的包（index.tsv 第一行 game.img\t字节数\t资源包号，artifact romfs = game.img）写进暂存目录。期望都按约定手写：
 *   ① 同名一对 → ok：.s2arm 删掉、.img 挪到 media/games/&lt;号&gt;/game.img、版本目录里 game.img 是指向它的链接、起局校验（BootContract.open）与指纹核对过
 *   ② 只有 .s2arm → missing_img，文件留着 ③ 只有 .img → missing_s2arm（带游戏号），文件留着；没变再扫不重报
 *   ④ 名字不同、头里游戏号对得上 → 按号配上 ⑤ 原生报 abi_mismatch → 码照传、两件都留着
 *   ⑥ 原生说 ok、.img 头里的资源包号却不是包里那行（A0 钉住的号）→ bad_file，.img 挪回导入文件夹、上一版的 game.img 换回、上一版照常能起
 *   ①b 装好后挪走媒体目录里的 game.img → BootContract.open 报 ImageMissing（带内容目录与 control，库页照常列出），放回照常起局
 *   ⑦ 装好后把媒体目录里的 game.img 换成别的一份（资源包号不同）/ 截短 → 起局校验拒；版本目录根上别的链接 → 指纹核对拒（放行只认 game.img）
 *   ⑧ pairMismatchCannotBoot：配错的一对（.s2arm 钉资源包号 A、.img 是 B）绕过原生 pair_mismatch 拦截强走暂存 / 安装 / 起局校验，
 *     断言一定起不来、且是起局校验（BootContract.requireImage）以资源包号不符拒的；负对照照常走拦截，结论同样是起不来，但拒在导入拦截、没走到起局校验
 *   ⑪ 还在拷不进解压（12-04 导入效率）：.s2arm 的 zstd 帧没走到尾 / 尾部是预分配的 0 / 缺内容校验 → 还在拷；.img 总长不够 / 目录表还是 0 /
 *     修改时间离现在不到 3 秒 → 还在拷；还在拷时扫描不调原生一步、不报、不记失败，拷完再扫照常导入；settled() 有文件在拷给 null、拷完给名字大小时间
 *   ⑩ 暂存目录装进游戏库是改名不是复制（12-04 导入效率，GameInstall.staged）：对象库里那份与暂存时是同一个 inode；
 *     负对照：同一份暂存走 GameInstall.directory（原先的复制）→ inode 不同。暂存的文件被改过（大小不变、SHA-256 不对）→ bad_file，不装
 */
public final class TwoFileImportTest {
    private static int failures, checks;
    private static final long TITLE = 0x0100000000ABCDEFL;
    private static final String GID = "0100000000ABCDEF";
    private static final String PID_A = "a".repeat(64), PID_B = "b".repeat(64);

    private static void check(boolean ok, String what) {
        checks++;
        System.out.println((ok ? "✓ " : "✗ ") + what);
        if (!ok) failures++;
    }

    private static byte[] nacp() {
        byte[] n = new byte[0x4000];
        byte[] name = "S2Arm two-file test".getBytes(StandardCharsets.UTF_8);
        System.arraycopy(name, 0, n, 0, name.length);
        for (int i = 0; i < 8; i++) n[0x3038 + i] = (byte) (TITLE >>> (8 * i));
        n[0x3060] = '1';
        return n;
    }

    /** IMG v1 头（pack/img.py）：魔数、游戏号、资源包号、整个文件长；其余是 0。 */
    static void writeImg(File f, String gid, String pid, int length) throws IOException {
        byte[] b = new byte[length];
        System.arraycopy("S2AIMG01".getBytes(StandardCharsets.US_ASCII), 0, b, 0, 8);
        b[8] = 1;
        System.arraycopy(gid.getBytes(StandardCharsets.US_ASCII), 0, b, 16, 16);
        System.arraycopy(pid.getBytes(StandardCharsets.US_ASCII), 0, b, 32, pid.length());
        for (int i = 0; i < 8; i++) b[128 + i] = (byte) ((long) length >>> (8 * i));
        f.getParentFile().mkdirs();
        Files.write(f.toPath(), b);
    }

    /** 原生解开后暂存目录的样子：程序（modules/）、IMG 里解出的 exefs / ctl、pack/ 的派生件与 A0 清单。game.img 那行钉住 pid / size。 */
    static void writeStage(File dir, String pid, int imgSize, String variant) throws IOException {
        Map<String, byte[]> files = new LinkedHashMap<>();
        files.put("exefs/main.npdm", new byte[128]);
        files.put("ctl/control.nacp", nacp());
        files.put("modules/main.patched.bin", new byte[4096]);
        files.put("modules/main.fixups.tsv", ("# BUILD_ID\t5332412d73656c667465737400000000\n# TARGET\tandroid\n# REWRITE_ABI\t"
            + BootContract.REWRITE_ABI + "\n# PATCH_OFF\t0x10000\n").getBytes(StandardCharsets.UTF_8));
        files.put("modules/main.gates.tsv", "0x100f0\tsvc\t1\t0x128\n".getBytes(StandardCharsets.UTF_8));
        files.put("modules/main.npdm", new byte[128]);
        files.put("shaders/direct/lib.pak", variant.getBytes(StandardCharsets.UTF_8));
        StringBuilder index = new StringBuilder(BootContract.IMAGE + "\t" + imgSize + "\t" + pid + "\n");
        long total = 0;
        for (Map.Entry<String, byte[]> e : files.entrySet()) {
            File f = new File(dir, e.getKey());
            f.getParentFile().mkdirs();
            Files.write(f.toPath(), e.getValue());
            index.append(e.getKey()).append('\t').append(e.getValue().length).append('\t').append(GamePack.sha256(e.getValue())).append('\n');
            total += e.getValue().length;
        }
        byte[] ix = index.toString().getBytes(StandardCharsets.UTF_8);
        String sha = GamePack.sha256(ix);
        Files.write(new File(dir, "index.tsv").toPath(), ix);
        Files.write(new File(dir, GamePack.ARTIFACT).toPath(), String.format(
            "{\n \"version\": 1,\n \"titleId\": \"%s\",\n \"contentRoot\": \"sha256-%s\",\n \"target\": \"android\",\n"
            + " \"guestAbi\": \"aarch64\",\n \"rewriteAbi\": \"%s\",\n \"runtime\": {\"version\": \"0.1.0\", \"backend\": \"vulkan\"},\n"
            + " \"package\": {\"manifest\": \"manifest.json\", \"indexSha256\": \"%s\", \"files\": %d, \"bytes\": %d},\n"
            + " \"npdm\": \"exefs/main.npdm\",\n \"control\": \"ctl/control.nacp\",\n \"romfs\": \"game.img\",\n"
            + " \"modules\": [{\"name\": \"main\", \"source\": \"revision\", \"image\": \"modules/main.patched.bin\","
            + " \"fixups\": \"modules/main.fixups.tsv\", \"gates\": \"modules/main.gates.tsv\", \"target\": \"android\"}]\n}\n",
            GID, sha, BootContract.REWRITE_ABI, sha, files.size() + 1, total + imgSize).getBytes(StandardCharsets.UTF_8));
        Files.write(new File(dir, "manifest.json").toPath(), String.format(
            "{\n \"version\": 2,\n \"files\": %d,\n \"total\": %d,\n \"index_sha256\": \"%s\"\n}", files.size() + 1, total + imgSize, sha)
            .getBytes(StandardCharsets.UTF_8));
    }

    // 假的原生一步：.s2arm 里写「码 资源包号 .img 字节数 变体」；码是 ok 而没给 .img → missing_img（同原生）
    static final List<String> staged = new ArrayList<>();
    static final TwoFileImport.Stager FAKE = (s2arm, img, stage) -> {
        String[] spec = Files.readString(s2arm.toPath()).trim().split(" ");
        staged.add(s2arm.getName() + (img == null ? "" : "+" + img.getName()));
        if (!"ok".equals(spec[0])) return new String[] {spec[0], GID, "fake " + spec[0]};
        if (img == null) return new String[] {TwoFileImport.Code.MISSING_IMG, GID, "no img"};
        writeStage(stage, spec[1], Integer.parseInt(spec[2]), spec[3]);
        return new String[] {TwoFileImport.Code.OK, GID, ""};
    };

    static final List<TwoFileImport.Result> results = new ArrayList<>();
    static final List<String> starts = new ArrayList<>();   // onImportStart：「s2arm名+img名=字节」
    static void scan(File media, File priv) { scan(media, priv, FAKE); }
    static void scan(File media, File priv, TwoFileImport.Stager stager) {
        results.clear(); starts.clear();
        TwoFileImport.scan(media, priv, stager, null, new TwoFileImport.Listener() {
            @Override public void result(TwoFileImport.Result r, GameInstall.Result installed) { results.add(r); }
            @Override public void onImportStart(String s2armName, String imgName, long bytes) { starts.add(s2armName + "+" + imgName + "=" + bytes); }
        });
    }
    static String codes() {
        StringBuilder b = new StringBuilder();
        for (TwoFileImport.Result r : results) b.append(r.code).append(':').append(r.file).append(' ');
        return b.toString().trim();
    }

    static boolean boots(File games) {
        try {
            File gameRoot = new File(games, GID);
            BootContract.Game game = BootContract.open(gameRoot);
            File revision = new File(gameRoot, game.revisionDir);
            byte[] index = Files.readAllBytes(new File(revision, "index.tsv").toPath());
            String sha = GamePack.sha256(index);
            List<GamePack.Entry> entries = GamePack.readIndex(Files.readAllBytes(new File(revision, "manifest.json").toPath()), index);
            GameFingerprint.verify(revision, entries, sha, GameFingerprint.currentReference(gameRoot, sha), null, GamePack.ARTIFACT);
            return true;
        } catch (Exception refused) {
            System.out.println("  (refused: " + refused.getMessage() + ")");
            return false;
        }
    }

    /** 异常（含 cause）的栈里有没有走过 BootContract 的这个方法：证明是起局校验那一层拒的，不是别处空跑。 */
    static boolean via(Throwable t, String method) {
        for (Throwable e = t; e != null; e = e.getCause())
            for (StackTraceElement f : e.getStackTrace())
                if (f.getClassName().endsWith("BootContract") && f.getMethodName().equals(method)) return true;
        return false;
    }

    // 原生口径的配对（同 pack_apply.c s2arm_stage ⑦）：.img 头里的资源包号对 .s2arm 钉的号，不同 → version_mismatch（12-04 走查 P6：同一款版本不同；不同款才是 pair_mismatch）
    static final String PAIR_TEXT = "这两个文件是这款游戏不同版本出的（本体或更新不同），请用同一版本出的 .s2arm 和 .img";
    static final TwoFileImport.Stager INTERCEPT = (s2arm, img, stage) -> {
        String[] spec = Files.readString(s2arm.toPath()).trim().split(" ");
        byte[] h = Files.readAllBytes(img.toPath());
        String pid = new String(h, 32, 64, StandardCharsets.US_ASCII);
        if (!pid.equals(spec[1])) return new String[] {TwoFileImport.Code.VERSION_MISMATCH, GID, PAIR_TEXT};
        return FAKE.stage(s2arm, img, stage);
    };

    /**
     * pairMismatchCannotBoot：配错的一对放行了也起不来。bypass = true 时假原生不做配对比对（绕过 pair_mismatch 拦截）：
     *   第 1 步强走暂存 + 安装（.s2arm 钉 A、.img 是 B）——安装事务暂存时调的 BootContract.validateRevision 就是起局那一处校验；
     *   第 2 步「硬装」：先用 A 的 .img 把这一版装好，再把媒体目录里的 game.img 换成 B（等于配错的一对已经落地），跑起局校验 BootContract.open。
     * bypass = false（负对照）：照原生口径比资源包号，拦在导入，什么都没装；起局同样不成，但拒的不是 requireImage。→ 读数行
     */
    static List<String> pairMismatchCannotBoot(boolean bypass) throws Exception {
        List<String> log = new ArrayList<>();
        Path root = Files.createTempDirectory("s2a-pair-mismatch");
        File media = root.resolve("media").toFile(), priv = root.resolve("files").toFile(), games = new File(priv, "games");
        File drop = TwoFileImport.dropDir(media), gameRoot = new File(games, GID), gameImg = new File(media, "games/" + GID + "/game.img");
        File s2arm = new File(drop, "Pair.s2arm"), wrong = new File(drop, "Pair.img"), stage = new File(priv, TwoFileImport.STAGE + "/stage");
        priv.mkdirs();
        Files.createDirectories(drop.toPath());
        Files.writeString(s2arm.toPath(), "ok " + PID_A + " 20000 mismatch");
        writeImg(wrong, GID, PID_B, 20000);
        String[] r = (bypass ? FAKE : INTERCEPT).stage(s2arm, wrong, stage);
        log.add("解开一步：码 " + r[0] + (r[2].isEmpty() ? "" : "，原因「" + r[2] + "」"));
        if (bypass) {
            check(r[0].equals(TwoFileImport.Code.OK), "⑧ 绕过拦截：解开一步放行（码 " + r[0] + "）");
            Files.createDirectories(gameImg.getParentFile().toPath());
            Files.move(wrong.toPath(), gameImg.toPath());
            try {
                GameInstall.install(games, GameInstall.withImage(GameInstall.directory(stage), gameImg), null);
                check(false, "⑧ 第 1 步：配错的一对居然装上了");
            } catch (Exception refused) {
                log.add("第 1 步 强走安装 → 拒：" + refused.getClass().getSimpleName() + ": " + refused.getMessage());
                log.add("  拒在：BootContract.validateRevision=" + via(refused, "validateRevision") + " requireImage=" + via(refused, "requireImage")
                    + " checkImage=" + via(refused, "checkImage"));
                check(via(refused, "requireImage") && via(refused, "checkImage") && refused.getMessage().contains("resource id " + PID_B)
                    && refused.getMessage().contains("not the package's " + PID_A), "⑧ 第 1 步：安装被起局同一处校验（requireImage → checkImage）以资源包号 B≠A 拒");
            }
            check(!new File(gameRoot, "current.json").exists(), "⑧ 第 1 步：没有任何版本被激活");
            // 第 2 步：硬装（A 的 .img 装好这一版），再换成配错的 B
            GameInstall.deleteTree(stage);
            File right = new File(drop, "Right.img");
            writeImg(right, GID, PID_A, 20000);
            File keep = root.resolve("wrong.img").toFile();
            Files.move(gameImg.toPath(), keep.toPath());
            Files.move(right.toPath(), gameImg.toPath());
            check(FAKE.stage(s2arm, gameImg, stage)[0].equals(TwoFileImport.Code.OK), "⑧ 第 2 步：硬装用的暂存解好");
            GameInstall.install(games, GameInstall.withImage(GameInstall.directory(stage), gameImg), null);
            check(boots(games), "⑧ 第 2 步：A 那份在位时这一版起得来（证明起局校验真在跑，不是一律拒）");
            Files.move(keep.toPath(), gameImg.toPath(), java.nio.file.StandardCopyOption.REPLACE_EXISTING);
            try {
                BootContract.open(gameRoot);
                check(false, "⑧ 第 2 步：配错的一对落地后居然过了起局校验");
            } catch (Exception refused) {
                log.add("第 2 步 起局校验 → 拒：" + refused.getClass().getSimpleName() + ": " + refused.getMessage());
                log.add("  拒在：BootContract.open→validateRevision=" + via(refused, "validateRevision") + " requireImage=" + via(refused, "requireImage")
                    + " checkImage=" + via(refused, "checkImage"));
                check(via(refused, "requireImage") && via(refused, "checkImage") && refused.getMessage().contains("resource id " + PID_B)
                    && refused.getMessage().contains("not the package's " + PID_A), "⑧ 第 2 步：起局校验（requireImage → checkImage）以资源包号 B≠A 拒");
            }
            check(!boots(games), "⑧ 第 2 步：起局 + 指纹核对整条路都不成");
        } else {
            check(r[0].equals(TwoFileImport.Code.VERSION_MISMATCH) && r[2].equals(PAIR_TEXT), "⑧ 负对照：照常拦在导入，码 version_mismatch、原因是给玩家的那句");
            try {
                BootContract.open(gameRoot);
                check(false, "⑧ 负对照：没装却起得来");
            } catch (Exception refused) {
                log.add("起局校验 → 拒：" + refused.getClass().getSimpleName() + ": " + refused.getMessage());
                log.add("  拒在：requireImage=" + via(refused, "requireImage") + " checkImage=" + via(refused, "checkImage"));
                check(!via(refused, "requireImage"), "⑧ 负对照：拒的不是起局的资源包号校验（根本没装）——与绕过时的差异");
            }
            check(wrong.isFile() && s2arm.isFile() && !gameImg.exists(), "⑧ 负对照：两件原样留在导入文件夹");
        }
        GameInstall.deleteTree(root.toFile());
        return log;
    }

    static Object inode(File f) throws IOException { return Files.getAttribute(f.toPath(), "unix:ino"); }

    /** ⑩：暂存目录里的 modules/main.patched.bin 在对象库里还是同一个 inode（改名）；复制的负对照、改坏的暂存各一遍 */
    static void stagedIsRenamed() throws Exception {
        Path root = Files.createTempDirectory("s2a-staged");
        File media = root.resolve("media").toFile(), priv = root.resolve("files").toFile(), games = new File(priv, "games");
        File drop = TwoFileImport.dropDir(media);
        priv.mkdirs();
        Files.createDirectories(drop.toPath());
        Object[] stagedIno = {null};
        TwoFileImport.Stager remember = (a, b, st) -> {
            String[] r = FAKE.stage(a, b, st);
            stagedIno[0] = inode(new File(st, "modules/main.patched.bin"));
            return r;
        };
        Files.writeString(new File(drop, "Move.s2arm").toPath(), "ok " + PID_A + " 20000 move");
        writeImg(new File(drop, "Move.img"), GID, PID_A, 20000);
        scan(media, priv, remember);
        File revision = new File(new File(games, GID), BootContract.readCurrent(new File(games, GID)).revisionDir);
        Object installedIno = inode(new File(revision, "modules/main.patched.bin"));   // 版本目录里是指向对象的链接，getAttribute 跟着读到对象
        check(codes().equals("ok:Move.s2arm") && stagedIno[0] != null && stagedIno[0].equals(installedIno) && boots(games),
            "⑩ 暂存文件改名进对象库（同一个 inode " + stagedIno[0] + " = " + installedIno + "），照常起局（" + codes() + "）");

        // 负对照：同样的暂存走原先的复制来源（GameInstall.directory）→ 对象是新写的一份，inode 不同
        File stage = root.resolve("copy-stage").toFile(), games2 = root.resolve("files2/games").toFile();
        File img2 = root.resolve("media2/game.img").toFile();
        writeImg(img2, GID, PID_A, 20000);
        writeStage(stage, PID_A, 20000, "copy");
        Object copyStaged = inode(new File(stage, "modules/main.patched.bin"));
        games2.mkdirs();
        GameInstall.install(games2, GameInstall.withImage(GameInstall.directory(stage), img2), null);
        File rev2 = new File(new File(games2, GID), BootContract.readCurrent(new File(games2, GID)).revisionDir);
        Object copyInstalled = inode(new File(rev2, "modules/main.patched.bin"));
        check(!copyStaged.equals(copyInstalled) && new File(stage, "modules/main.patched.bin").isFile(),
            "⑩ 负对照：复制来源装进去是另一个 inode（" + copyStaged + " ≠ " + copyInstalled + "），暂存那份原样还在");

        // 暂存被改过（大小不变、SHA-256 不对）：改名前要先核，核不上退回复制并核对 → 照样报包坏，不装
        String was = BootContract.readCurrent(new File(games, GID)).contentRoot;
        TwoFileImport.Stager tamper = (a, b, st) -> {
            String[] r = FAKE.stage(a, b, st);
            // 改这一版独有的那个文件（别的文件对象库里已有同 SHA 的一份，直接用对象库那份，不读暂存）
            Files.write(new File(st, "shaders/direct/lib.pak").toPath(), "TAMPERED".getBytes(StandardCharsets.UTF_8));
            return r;
        };
        Files.writeString(new File(drop, "Bad.s2arm").toPath(), "ok " + PID_B + " 20000 tampered");
        writeImg(new File(drop, "Bad.img"), GID, PID_B, 20000);
        scan(media, priv, tamper);
        check(codes().equals("bad_file:Bad.s2arm") && results.get(0).detail.contains("does not match index.tsv")
            && BootContract.readCurrent(new File(games, GID)).contentRoot.equals(was),
            "⑩ 暂存文件被改过 → " + codes() + "（" + (results.isEmpty() ? "" : results.get(0).detail) + "），当前版本没动");
        GameInstall.deleteTree(root.toFile());
    }

    // zstd 帧（RFC 8878）：魔数、帧头描述符（checksum 时置 Content_Checksum_flag）、窗口描述符 0x38，原始块每块 ≤ 64 KB，最后一块置 Last_Block，按需带 4 字节校验
    static byte[] zstdRaw(byte[] in, boolean checksum) {
        java.io.ByteArrayOutputStream z = new java.io.ByteArrayOutputStream();
        z.writeBytes(new byte[] {0x28, (byte) 0xb5, 0x2f, (byte) 0xfd, (byte) (checksum ? 0x04 : 0x00), 0x38});
        int off = 0;
        do {
            int k = Math.min(65536, in.length - off), last = off + k == in.length ? 1 : 0, bh = last | (k << 3);
            z.writeBytes(new byte[] {(byte) bh, (byte) (bh >>> 8), (byte) (bh >>> 16)});
            z.write(in, off, k);
            off += k;
        } while (off < in.length);
        if (checksum) z.writeBytes(new byte[] {1, 2, 3, 4});
        return z.toByteArray();
    }

    /** IMG 头 + 末尾目录表（前 8 字节：槽数 4、条目 1）；tocZero = 目录表还是 0（预分配、尾部没写到） */
    static void writeImgWithToc(File f, int length, boolean tocZero) throws IOException {
        writeImg(f, GID, PID_A, length);
        byte[] b = Files.readAllBytes(f.toPath());
        long toc = length - 64;
        for (int i = 0; i < 8; i++) { b[112 + i] = (byte) (toc >>> (8 * i)); b[120 + i] = (byte) (64L >>> (8 * i)); }
        if (!tocZero) { b[(int) toc] = 4; b[(int) toc + 4] = 1; }
        Files.write(f.toPath(), b);
    }

    static void stillCopying() throws Exception {
        Path root = Files.createTempDirectory("s2a-copying");
        File media = root.resolve("media").toFile(), priv = root.resolve("files").toFile(), drop = TwoFileImport.dropDir(media);
        priv.mkdirs();
        Files.createDirectories(drop.toPath());
        byte[] payload = new byte[200_000];
        for (int i = 0; i < payload.length; i++) payload[i] = (byte) (i * 13);
        File z = new File(drop, "Z.s2arm");
        byte[] whole = zstdRaw(payload, true);
        Files.write(z.toPath(), whole);
        check(TwoFileImport.frameComplete(z), "⑪ zstd 帧完整（4 块、带校验）→ 拷完");
        Files.write(z.toPath(), java.util.Arrays.copyOf(whole, whole.length - 4));
        check(!TwoFileImport.frameComplete(z), "⑪ 差 4 字节内容校验 → 还在拷");
        Files.write(z.toPath(), java.util.Arrays.copyOf(whole, 70_000));
        check(!TwoFileImport.frameComplete(z), "⑪ 拷到第 2 块中间 → 还在拷");
        byte[] pre = new byte[whole.length];
        System.arraycopy(whole, 0, pre, 0, 65536 + 9);
        Files.write(z.toPath(), pre);
        check(!TwoFileImport.frameComplete(z), "⑪ 先占满长度、尾部还是 0（预分配）→ 还在拷");
        Files.write(z.toPath(), "ok whatever".getBytes(StandardCharsets.UTF_8));
        check(TwoFileImport.frameComplete(z), "⑪ 不是 zstd → 不当在拷（交给原生报 bad_file，不永远卡住）");
        Files.write(z.toPath(), zstdRaw(payload, false));
        check(TwoFileImport.frameComplete(z), "⑪ 不带校验的完整帧 → 拷完");

        long t = System.currentTimeMillis();
        File img = new File(drop, "Z.img");
        writeImgWithToc(img, 20000, false);
        java.nio.channels.FileChannel.open(img.toPath(), java.nio.file.StandardOpenOption.WRITE).truncate(15000).close();
        check(!TwoFileImport.imageComplete(img, t + 60_000), "⑪ .img 比头里总长短 → 还在拷");
        writeImgWithToc(img, 20000, true);
        check(!TwoFileImport.imageComplete(img, t + 60_000), "⑪ .img 长度够、目录表还是 0（预分配）→ 还在拷");
        writeImgWithToc(img, 20000, false);
        check(!TwoFileImport.imageComplete(img, img.lastModified() + 1000), "⑪ .img 齐了但 1 秒前还在写 → 还在拷");
        check(TwoFileImport.imageComplete(img, img.lastModified() + TwoFileImport.QUIET_MS), "⑪ .img 齐了、安静 3 秒 → 拷完");

        // 扫描：.img 还在拷 → 不调原生一步、不报、不记；拷完再扫 → 照常导入。负对照：同一对拷完时原生一步确实被调到
        java.util.function.LongSupplier was = TwoFileImport.clock;
        int[] calls = {0};
        TwoFileImport.Stager count = (a, b, st) -> { calls[0]++; return FAKE.stage(a, b, st); };
        Files.writeString(z.toPath(), "ok " + PID_A + " 20000 copying");
        writeImgWithToc(img, 20000, false);
        java.nio.channels.FileChannel.open(img.toPath(), java.nio.file.StandardOpenOption.WRITE).truncate(15000).close();
        TwoFileImport.clock = () -> System.currentTimeMillis() + 60_000;
        check(TwoFileImport.settled(media) == null, "⑪ settled：有文件在拷 → null（轮询不扫）");
        scan(media, priv, count);
        check(calls[0] == 0 && results.isEmpty() && z.isFile() && img.isFile(), "⑪ .img 还在拷：原生一步没被调（" + calls[0] + " 次）、不报（" + codes() + "）");
        writeImgWithToc(img, 20000, false);
        TwoFileImport.clock = () -> img.lastModified() + 500;
        scan(media, priv, count);
        check(calls[0] == 0 && results.isEmpty(), "⑪ 拷满了但刚写完 0.5 秒：还不导（" + calls[0] + " 次）");
        TwoFileImport.clock = () -> System.currentTimeMillis() + 60_000;
        String sig = TwoFileImport.settled(media);
        check(sig != null && sig.contains("Z.img:20000:") && sig.contains("Z.s2arm:"), "⑪ settled：拷完 → 名字大小时间（" + sig + "）");
        check(sig != null && sig.equals(TwoFileImport.settled(media)), "⑪ settled：没变再看一样（轮询不重扫）");
        scan(media, priv, count);
        check(calls[0] == 1 && codes().equals("ok:Z.s2arm"), "⑪ 负对照 / 拷完再扫：原生一步调到 1 次、照常导入（" + codes() + "）");
        check("".equals(TwoFileImport.settled(media)), "⑪ 导入后文件夹空了：settled 给空串");
        // .s2arm 还在拷（真 zstd 帧拷了一半）、.img 早就齐了：同样不进解压
        Files.write(z.toPath(), java.util.Arrays.copyOf(whole, 70_000));
        writeImgWithToc(img, 20000, false);
        scan(media, priv, count);
        check(calls[0] == 1 && results.isEmpty(), "⑪ .s2arm 还在拷：原生一步没被调、不报（" + codes() + "）");
        // 判过拷完的 .s2arm 记住（大小 / 修改时间没变不再走块头）；变了照样重判——同一路径先完整、再换成拷了一半的（负对照：记住不能盖过真变化）
        Files.write(z.toPath(), whole);
        check(!TwoFileImport.copying(z), "⑪ 完整的帧：拷完（记住）");
        Files.write(z.toPath(), java.util.Arrays.copyOf(whole, 70_000));
        check(TwoFileImport.copying(z), "⑪ 同一路径换成拷了一半的：大小变了、重判为还在拷");
        // 不是 S2Arm 的 .img（够长、没有魔数）不挡轮询
        Files.delete(z.toPath()); Files.delete(img.toPath());
        Files.write(new File(drop, "holiday.img").toPath(), new byte[4096]);
        check("holiday.img:4096:".regionMatches(0, String.valueOf(TwoFileImport.settled(media)), 0, 17), "⑪ 别的 .img 不挡：settled 照给（" + TwoFileImport.settled(media) + "）");
        TwoFileImport.clock = was;
        GameInstall.deleteTree(root.toFile());
    }

    public static void main(String[] args) throws Exception {
        // 下面各段的文件都是刚写的：钟往后拨 1 分钟，「.img 最后一次写入后安静 3 秒」不用真等（⑪ 专门测这一条）
        TwoFileImport.clock = () -> System.currentTimeMillis() + 60_000;
        stillCopying();
        Path root = Files.createTempDirectory("s2a-two-file");
        File media = root.resolve("media").toFile(), priv = root.resolve("files").toFile(), games = new File(priv, "games");
        File drop = TwoFileImport.dropDir(media), gameImg = new File(media, "games/" + GID + "/game.img");
        priv.mkdirs();

        // ①
        TwoFileImport.scan(media, priv, FAKE, null, (r, i) -> results.add(r));
        check(drop.isDirectory() && results.isEmpty(), "空扫：建出导入文件夹、不报结果");
        Files.writeString(new File(drop, "Game.s2arm").toPath(), "ok " + PID_A + " 20000 one");
        writeImg(new File(drop, "Game.img"), GID, PID_A, 20000);
        long pairBytes = new File(drop, "Game.s2arm").length() + new File(drop, "Game.img").length();
        scan(media, priv);
        check(codes().equals("ok:Game.s2arm"), "① 同名一对：" + codes());
        check(starts.equals(List.of("Game.s2arm+Game.img=" + pairBytes)), "① 开始导入事件：一次、带两个文件名与合计字节 " + pairBytes + "（" + starts + "）");
        check(!new File(drop, "Game.s2arm").exists() && !new File(drop, "Game.img").exists(), "① 导入文件夹清空（.s2arm 删、.img 挪走）");
        check(gameImg.isFile() && gameImg.length() == 20000, "① .img 落在 media/games/<号>/game.img");
        File revision = new File(new File(games, GID), BootContract.readCurrent(new File(games, GID)).revisionDir);
        Path link = new File(revision, "game.img").toPath();
        check(Files.isSymbolicLink(link) && Files.readSymbolicLink(link).equals(gameImg.getAbsoluteFile().toPath()),
            "① 版本目录里 game.img 是指向媒体目录那份的链接（服务层读 programDir/game.img）");
        check(boots(games), "① 起局校验 + 指纹核对过");
        check(!new File(priv, TwoFileImport.STAGE + "/stage").exists(), "① 暂存目录不留");
        // ①b 玩家在文件管理器里挪走 / 删了媒体目录那份 game.img：起局照旧拒，但拒的是 ImageMissing（库页据此照常列出、说怎么放回），
        //    带着能读出名字的内容目录和 control 路径；放回来就照常起局
        File aside = new File(gameImg.getPath() + ".aside");
        check(gameImg.renameTo(aside), "①b 挪走 game.img");
        try {
            BootContract.open(new File(games, GID));
            check(false, "①b game.img 不见了还能打开");
        } catch (BootContract.ImageMissing missing) {
            check(new File(missing.content, missing.control).isFile() && missing.control.equals("ctl/control.nacp"),
                "①b ImageMissing 带内容目录与 control（" + missing.content + " / " + missing.control + "）");
        } catch (BootContract.BadGame other) {
            check(false, "①b game.img 不见了应报 ImageMissing，实际：" + other.getMessage());
        }
        check(aside.renameTo(gameImg) && boots(games), "①b 放回 game.img 照常起局");

        // ② ③
        Files.writeString(new File(drop, "Lonely.s2arm").toPath(), "ok " + PID_B + " 20000 two");
        writeImg(new File(drop, "Orphan.img"), "0100000000999999", PID_B, 20000);
        scan(media, priv);
        check(codes().equals("missing_img:Lonely.s2arm missing_s2arm:Orphan.img"), "②③ 只有 .s2arm / 只有 .img：" + codes());
        check(results.size() == 2 && results.get(1).titleId.equals("0100000000999999"), "③ missing_s2arm 带 .img 头里的游戏号");
        check(new File(drop, "Lonely.s2arm").exists() && new File(drop, "Orphan.img").exists(), "②③ 文件原样留着");
        staged.clear();
        scan(media, priv);
        check(results.isEmpty() && staged.isEmpty(), "②③ 没变再扫：不重报、不重解（" + codes() + "）");
        new File(drop, "Orphan.img").delete();

        // ④ 名字对不上，按头里的游戏号配
        writeImg(new File(drop, "renamed.img"), GID, PID_B, 20000);
        scan(media, priv);
        check(codes().equals("ok:Lonely.s2arm"), "④ 按游戏号配上：" + codes());
        check(starts.size() == 1 && starts.get(0).startsWith("Lonely.s2arm+renamed.img="), "④ 名字不同、按游戏号配上的一对也报开始导入：" + starts);
        check(boots(games), "④ 换成新一对后照常起局");

        // ⑤
        Files.writeString(new File(drop, "Phone.s2arm").toPath(), "abi_mismatch");
        writeImg(new File(drop, "Phone.img"), GID, PID_A, 20000);
        scan(media, priv);
        check(codes().equals("abi_mismatch:Phone.s2arm"), "⑤ 原生码照传：" + codes());
        check(new File(drop, "Phone.s2arm").exists() && new File(drop, "Phone.img").exists(), "⑤ 两件都留着");
        new File(drop, "Phone.s2arm").delete(); new File(drop, "Phone.img").delete();

        // ⑤b 原生第 4 列：no_space 带「还差字节」→ needBytes；别的码即使带了也不算；包旧 → pack_too_old 照传
        for (String[] c : new String[][] {{TwoFileImport.Code.NO_SPACE, "123456789", "123456789"}, {TwoFileImport.Code.PACK_TOO_OLD, "777", "0"},
                {TwoFileImport.Code.APP_TOO_OLD, "", "0"}}) {
            File cs = new File(drop, "Full.s2arm"), ci = new File(drop, "Full.img");
            Files.writeString(cs.toPath(), c[0] + " " + System.nanoTime()); writeImg(ci, GID, PID_A, 20000);
            TwoFileImport.Stager native4 = (a, b, st) -> c[1].isEmpty() ? new String[] {c[0], GID, "fake"} : new String[] {c[0], GID, "fake", c[1]};
            scan(media, priv, native4);
            check(codes().equals(c[0] + ":Full.s2arm") && results.get(0).needBytes == Long.parseLong(c[2]),
                "⑤b " + c[0] + " 第 4 列「" + c[1] + "」→ needBytes " + (results.isEmpty() ? "?" : results.get(0).needBytes) + "（期望 " + c[2] + "）");
            cs.delete(); ci.delete();
        }

        // ⑨ 失败记录只记看文件就能下结论的码（12-04 走查 P4）：期望按约定手写
        //   no_space / 运行库没载上（Retry）/ 游戏在跑（存储锁忙 → game_running）不记：文件没变再扫照样再试、再报；
        //   pair_mismatch 记：没变再扫不重试；clearFailures()（界面「刷新」）后照常再试
        {
            File cs = new File(drop, "Again.s2arm"), ci = new File(drop, "Again.img");
            Files.writeString(cs.toPath(), "not-zstd fake"); writeImg(ci, GID, PID_B, 20000);   // 同 ④ 装好的那一版的资源包号：后面 ⑦ 拿 A 当「别的一份」
            int[] calls = {0};
            TwoFileImport.Stager full = (a, b, st) -> { calls[0]++; return new String[] {TwoFileImport.Code.NO_SPACE, GID, "fake", "1000"}; };
            scan(media, priv, full); scan(media, priv, full);
            check(calls[0] == 2 && codes().equals("no_space:Again.s2arm"), "⑨ no_space 不记：没变再扫又试了一次、又报（调用 " + calls[0] + " 次，第二遍 " + codes() + "）");
            calls[0] = 0;
            TwoFileImport.Stager noRuntime = (a, b, st) -> { calls[0]++; throw new TwoFileImport.Retry("native library unavailable: fake", null); };
            scan(media, priv, noRuntime); scan(media, priv, noRuntime);
            check(calls[0] == 2 && codes().equals("bad_file:Again.s2arm"), "⑨ 运行库没载上（Retry）不记：又试了一次（调用 " + calls[0] + " 次，第二遍 " + codes() + "）");
            calls[0] = 0;
            TwoFileImport.Stager mismatch = (a, b, st) -> { calls[0]++; return new String[] {TwoFileImport.Code.PAIR_MISMATCH, GID, "fake"}; };
            scan(media, priv, mismatch); scan(media, priv, mismatch);
            check(calls[0] == 1 && results.isEmpty(), "⑨ pair_mismatch 记：没变再扫不重试、不重报（调用 " + calls[0] + " 次）");
            TwoFileImport.clearFailures();
            scan(media, priv, mismatch);
            check(calls[0] == 2 && codes().equals("pair_mismatch:Again.s2arm"), "⑨ clearFailures() 之后照常再试、再报（调用 " + calls[0] + " 次，" + codes() + "）");
            // 游戏在跑：这一款的存储锁被占着（:game 进程拿着到退出）→ game_running、两件原样回导入文件夹；占着时再扫照样再试；放开后导入成功
            Files.writeString(cs.toPath(), "ok " + PID_B + " 20000 busy");
            String was = BootContract.readCurrent(new File(games, GID)).contentRoot;
            try (GameStorage held = GameStorage.acquire(priv, GID)) {
                scan(media, priv);
                check(codes().equals("game_running:Again.s2arm") && cs.isFile() && ci.isFile()
                    && BootContract.readCurrent(new File(games, GID)).contentRoot.equals(was), "⑨ 锁忙 → " + codes() + "，两件留在导入文件夹、当前版本没动");
                staged.clear();
                scan(media, priv);
                check(staged.size() == 1 && codes().equals("game_running:Again.s2arm"), "⑨ 锁忙不记：还占着时再扫又试了一次（" + staged + "）");
            }
            scan(media, priv);
            check(codes().equals("ok:Again.s2arm") && boots(games), "⑨ 游戏退出（锁放开）后再扫：导入成功、照常起局（" + codes() + "）");
        }

        // ⑥ .img 的资源包号不是包里钉住的那个：安装事务拒，什么都换回去
        String before = BootContract.readCurrent(new File(games, GID)).contentRoot;
        Files.writeString(new File(drop, "Mixed.s2arm").toPath(), "ok " + PID_A + " 20000 three");
        writeImg(new File(drop, "Mixed.img"), GID, PID_B, 20000);
        scan(media, priv);
        check(codes().equals("bad_file:Mixed.s2arm") && results.get(0).detail.contains("different version of the game's resources"), "⑥ 资源包号不对：" + codes() + " " + (results.isEmpty() ? "" : results.get(0).detail));
        check(new File(drop, "Mixed.img").isFile() && new File(drop, "Mixed.s2arm").isFile(), "⑥ .img 挪回导入文件夹、.s2arm 留着");
        check(BootContract.readCurrent(new File(games, GID)).contentRoot.equals(before) && boots(games), "⑥ 上一版没动、game.img 换回、照常起局");
        new File(drop, "Mixed.s2arm").delete(); new File(drop, "Mixed.img").delete();

        // ⑦
        Path saved = root.resolve("saved.img");
        Files.copy(gameImg.toPath(), saved);
        writeImg(gameImg, GID, PID_A, 20000);
        check(!boots(games), "⑦ 媒体目录里的 game.img 换成别的一份（资源包号不同）→ 起局拒");
        writeImg(gameImg, GID, PID_B, 19000);
        check(!boots(games), "⑦ game.img 长度不对 → 起局拒");
        Files.copy(saved, gameImg.toPath(), java.nio.file.StandardCopyOption.REPLACE_EXISTING);
        check(boots(games), "⑦ 换回原来那份 → 照常起局");
        File cur = new File(new File(games, GID), BootContract.readCurrent(new File(games, GID)).revisionDir);
        Path other = new File(cur, "other.img").toPath();
        Files.createSymbolicLink(other, gameImg.getAbsoluteFile().toPath());
        check(!boots(games), "⑦ 版本目录根上别的链接 → 指纹核对拒（只放行 game.img）");
        Files.delete(other);

        GameInstall.deleteTree(root.toFile());

        stagedIsRenamed();

        // ⑧ pairMismatchCannotBoot：绕过拦截 / 负对照（照常拦截）各跑一遍，读数原文打出来
        System.out.println("—— pairMismatchCannotBoot（绕过 pair_mismatch 拦截）");
        for (String line : pairMismatchCannotBoot(true)) System.out.println("  " + line);
        System.out.println("—— pairMismatchCannotBoot 负对照（照常走拦截）");
        for (String line : pairMismatchCannotBoot(false)) System.out.println("  " + line);
        System.out.println((failures == 0 ? "✓" : "✗") + " TwoFileImport：" + checks + " 项，" + failures + " 处不符");
        if (failures != 0) System.exit(1);
    }
}

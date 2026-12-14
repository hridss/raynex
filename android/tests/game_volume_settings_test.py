#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 S2Arm contributors
"""游戏音量（按款 0–100，同 iOS #1186）的安卓这一层：真 GameVolumeSettings / GameVolume，Android 边界与 JNI 换成离线替身。
核：
- 起局：这款存过不是 100 才设 S2A_AUDIO_VOLUME（值 = 存的数）；没存过 / 100 / 程序号不合规不设；一个进程只设一次；
- 局内五档：勾上现在那一档；选了别的当场调 NativeBridge.setGameVolume 并存下来；选同一档什么都不做；
- 游戏库滑条：初值 = 存的数；确定才存、存了回调；没改不存；
- 接线：MainActivity 在起局 try 里设（同游戏语言那一处，在起宿主之前），四指菜单只在游戏局有「声音」这一行；
  游戏库面板对准哪款按钮就调哪款，面板没游戏时收起；NativeBridge 声明的 JNI 在 bridge.cpp 实现并调 S2A_AudioSetVolume；
  game_volume.c 在单库链接名单里、例外登记里那一行删了；C# 绑定 s2a_audio_volume，会话送数那一处乘它。
负对照（各自红在点名那一项）：起局 100 也设；局内选了不调 JNI；MainActivity 不设；单库名单里没有 game_volume.c。
没跑真机、没渲染布局；声音真的变小 / 静音见 tests/android_game_volume_test.sh（真 AAudio 会话 + 真环 + 真 game_volume.c）。
"""
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import unittest

ANDROID = Path(__file__).resolve().parents[1]
REPO = ANDROID.parent
JAVA = ANDROID / 'app/src/main/java/org/s2arm/android'

STUBS = {
'android/content/Context.java': '''package android.content; public class Context { public java.io.File files;
 public java.io.File getFilesDir(){return files;}
 public android.content.res.Resources getResources(){return new android.content.res.Resources();}
 public String getString(int id,Object... a){return "resource:"+id+(a.length==0?"":java.util.Arrays.toString(a));}}''',
'android/content/res/Resources.java': '''package android.content.res; public class Resources { public android.util.DisplayMetrics getDisplayMetrics(){return new android.util.DisplayMetrics();} }''',
'android/util/DisplayMetrics.java': '''package android.util; public class DisplayMetrics { public float density=1f; }''',
'android/content/Intent.java': '''package android.content; public class Intent {public java.util.Map<String,String> m=new java.util.HashMap<>(); public Intent putExtra(String k,String v){m.put(k,v);return this;} public String getStringExtra(String k){return m.get(k);}}''',
'android/content/DialogInterface.java': '''package android.content; public class DialogInterface { public boolean dismissed; public interface OnClickListener { void onClick(DialogInterface d,int which); } public void dismiss(){dismissed=true;} }''',
'android/app/Activity.java': '''package android.app; public class Activity extends android.content.Context {}''',
'android/app/AlertDialog.java': '''package android.app; public class AlertDialog extends android.content.DialogInterface {
 public static java.util.List<String> shown=new java.util.ArrayList<>(); public static CharSequence[] items; public static int checked; public static android.content.DialogInterface.OnClickListener choose, ok;
 public static class Builder { String d=""; public Builder(Activity a){} public Builder setTitle(int i){d+="title:"+i;return this;} public Builder setView(Object v){d+=" view";return this;}
  public Builder setSingleChoiceItems(CharSequence[] x,int c,android.content.DialogInterface.OnClickListener l){items=x;checked=c;choose=l;d+=" choice";return this;}
  public Builder setPositiveButton(int i,android.content.DialogInterface.OnClickListener l){ok=l;d+=" ok:"+i;return this;} public Builder setNegativeButton(int i,Object l){d+=" cancel:"+i;return this;}
  public AlertDialog show(){shown.add(d);return new AlertDialog();} } }''',
'android/view/View.java': '''package android.view; public class View { public View(android.content.Context c){} public void setPadding(int a,int b,int c,int d){} }''',
'android/widget/LinearLayout.java': '''package android.widget; public class LinearLayout extends android.view.View { public static final int VERTICAL=1; public LinearLayout(android.content.Context c){super(c);} public void setOrientation(int o){} public void addView(android.view.View v){} }''',
'android/widget/TextView.java': '''package android.widget; public class TextView extends android.view.View { public CharSequence text; public TextView(android.content.Context c){super(c);} public void setText(CharSequence t){text=t;} }''',
'android/widget/SeekBar.java': '''package android.widget; public class SeekBar extends android.view.View { public static SeekBar last; public int max, progress; public OnSeekBarChangeListener l;
 public interface OnSeekBarChangeListener { void onProgressChanged(SeekBar s,int p,boolean u); void onStartTrackingTouch(SeekBar s); void onStopTrackingTouch(SeekBar s); }
 public SeekBar(android.content.Context c){super(c);last=this;} public void setMax(int m){max=m;} public void setProgress(int p){progress=p;} public int getProgress(){return progress;}
 public void setOnSeekBarChangeListener(OnSeekBarChangeListener x){l=x;} public void drag(int p){progress=p;l.onProgressChanged(this,p,true);} }''',
'android/widget/Toast.java': '''package android.widget; public class Toast { public static final int LENGTH_LONG=1; public static int made; public static Toast makeText(android.content.Context c,int r,int d){made++;return new Toast();} public void show(){} }''',
'android/system/ErrnoException.java': '''package android.system; public class ErrnoException extends Exception {}''',
'android/system/Os.java': '''package android.system; public class Os {public static java.util.Map<String,String> env=new java.util.HashMap<>(); public static int sets; public static void setenv(String k,String v,boolean b)throws ErrnoException{env.put(k,v);sets++;}}''',
'android/util/Log.java': '''package android.util; public class Log {public static int i(String a,String b){return 0;} public static int w(String a,String b,Throwable t){return 0;} }''',
'android/R.java': '''package android; public class R {public static class string {public static final int cancel=2, ok=3;}}''',
'org/s2arm/android/R.java': '''package org.s2arm.android; public class R {public static class string {public static final int game_volume=10, game_volume_item=11, game_volume_mute=12, game_volume_save_failed=13;}}''',
'org/s2arm/android/GameActivity.java': '''package org.s2arm.android; final class GameActivity { static final String TITLE_EXTRA="org.s2arm.android.TITLE"; }''',
'org/s2arm/android/NativeBridge.java': '''package org.s2arm.android; final class NativeBridge { static java.util.List<Integer> volumes=new java.util.ArrayList<>(); static void setGameVolume(int p){volumes.add(p);} }''',
}

PROBE = r'''package org.s2arm.android;
import android.app.*; import android.content.*; import android.system.Os; import android.widget.*; import java.io.File; import java.nio.file.*;
public final class Probe {
  static int checks;
  static void eq(Object got,Object want,String what){checks++; if(!java.util.Objects.equals(got,want)) throw new AssertionError(what+": got "+got+" want "+want);}
  static Activity at(File dir){Activity a=new Activity(); a.files=dir; return a;}
  static Intent game(String id){Intent i=new Intent(); if(id!=null) i.putExtra(GameActivity.TITLE_EXTRA,id); return i;}
  static void reset(){ try{ java.lang.reflect.Field f=GameVolumeSettings.class.getDeclaredField("applied"); f.setAccessible(true); f.setBoolean(null,false);}catch(Exception e){throw new RuntimeException(e);} Os.env.clear(); Os.sets=0; }
  public static void main(String[] a) throws Exception {
    File dir=Files.createTempDirectory("s2a-volume-probe").toFile(); Activity act=at(dir); String id="0100ABCD00000001";
    // 起局：没存过不设
    reset(); GameVolumeSettings.apply(act, game(id)); eq(Os.env.containsKey("S2A_AUDIO_VOLUME"), false, "never set: no env");
    // 存 100 = 回到没设过，也不设
    GameVolume.write(dir,id,100); reset(); GameVolumeSettings.apply(act, game(id)); eq(Os.sets, 0, "100: no env");
    // 存 50：设 50；一个进程只设一次
    GameVolume.write(dir,id,50); reset(); GameVolumeSettings.apply(act, game(id)); eq(Os.env.get("S2A_AUDIO_VOLUME"), "50", "50: env 50");
    GameVolume.write(dir,id,25); GameVolumeSettings.apply(act, game(id)); eq(Os.env.get("S2A_AUDIO_VOLUME"), "50", "second apply in the same process: unchanged");
    // 静音：设 0
    GameVolume.write(dir,id,0); reset(); GameVolumeSettings.apply(act, game(id)); eq(Os.env.get("S2A_AUDIO_VOLUME"), "0", "mute: env 0");
    // 没带程序号 / 不合规：不设
    reset(); GameVolumeSettings.apply(act, game(null)); eq(Os.sets, 0, "no title: no env");
    reset(); GameVolumeSettings.apply(act, game("../../x")); eq(Os.sets, 0, "bad title: no env");
    // 局内五档：勾上现在那一档（75），选 25 → 当场 JNI + 存
    GameVolume.write(dir,id,75); GameVolumeSettings.showInGame(act,id);
    eq(AlertDialog.items.length, 5, "five steps"); eq(String.valueOf(AlertDialog.items[0]), "resource:12", "first step is Mute"); eq(String.valueOf(AlertDialog.items[2]), "50%", "third step 50%");
    eq(AlertDialog.checked, 3, "current step checked");
    DialogInterface d=new DialogInterface(); AlertDialog.choose.onClick(d,1);
    eq(d.dismissed, true, "dialog closes"); eq(NativeBridge.volumes.toString(), "[25]", "live: JNI 25"); eq(GameVolume.read(dir,id), 25, "stored 25");
    // 选同一档：不调不存
    GameVolumeSettings.showInGame(act,id); AlertDialog.choose.onClick(new DialogInterface(),1);
    eq(NativeBridge.volumes.size(), 1, "same step: no JNI");
    // 滑条调出来的值不在五档上：一档都不勾
    GameVolume.write(dir,id,60); GameVolumeSettings.showInGame(act,id); eq(AlertDialog.checked, -1, "off-step value: none checked");
    // 局内选 100：JNI 100、文件删掉
    AlertDialog.choose.onClick(new DialogInterface(),4); eq(NativeBridge.volumes.get(NativeBridge.volumes.size()-1), 100, "live 100");
    eq(new File(dir,"game_volume/"+id).exists(), false, "100 deletes the file");
    // 菜单那一行的字
    eq(GameVolumeSettings.item(act,id), "resource:11[100%]", "menu row shows 100%");
    GameVolume.write(dir,id,0); eq(GameVolumeSettings.item(act,id), "resource:11[resource:12]", "menu row shows Mute");
    // 游戏库滑条：初值 = 存的数；拖到 40、确定 → 存、回调；没改不存
    GameVolume.write(dir,id,80); int[] changed={0};
    GameVolumeSettings.showLibrary(act,id,()->changed[0]++);
    eq(SeekBar.last.max, 100, "slider 0-100"); eq(SeekBar.last.progress, 80, "slider starts at the stored value");
    SeekBar.last.drag(40); AlertDialog.ok.onClick(new DialogInterface(),0);
    eq(GameVolume.read(dir,id), 40, "slider OK stores"); eq(changed[0], 1, "changed callback");
    eq(NativeBridge.volumes.size(), 2, "library does not touch a running game");
    GameVolumeSettings.showLibrary(act,id,()->changed[0]++); AlertDialog.ok.onClick(new DialogInterface(),0);
    eq(changed[0], 1, "unchanged slider: no store, no callback");
    System.out.println("PROBE PASS "+checks);
  }
}'''


def compile_and_run(java_overrides=None):
    """编真 GameVolumeSettings / GameVolume + 替身 + 探针，跑探针；java_overrides = {文件名: 改过的源码}（负对照用）。"""
    with tempfile.TemporaryDirectory() as t:
        t = Path(t)
        src = t / 'src'
        for rel, body in STUBS.items():
            p = src / rel
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_text(body, encoding='utf-8')
        pkg = src / 'org/s2arm/android'
        for name in ('GameVolume.java', 'GameVolumeSettings.java'):
            body = (java_overrides or {}).get(name) or (JAVA / name).read_text(encoding='utf-8')
            (pkg / name).write_text(body, encoding='utf-8')
        (pkg / 'Probe.java').write_text(PROBE, encoding='utf-8')
        files = [str(p) for p in src.rglob('*.java')]
        out = t / 'out'
        javac = subprocess.run(['javac', '-encoding', 'UTF-8', '-d', str(out), *files], capture_output=True, text=True)
        if javac.returncode:
            return javac.returncode, javac.stdout + javac.stderr
        run = subprocess.run(['java', '-cp', str(out), 'org.s2arm.android.Probe'], capture_output=True, text=True)
        return run.returncode, run.stdout + run.stderr


def read(rel):
    return (REPO / rel).read_text(encoding='utf-8')


def wiring(sources):
    """接线检查：返回不满足的项（空 = 全满足）。sources = {相对路径: 源码}。"""
    bad = []
    main = sources['android/app/src/main/java/org/s2arm/android/MainActivity.java']
    lang = main.find('GameLanguageSettings.apply(getIntent());')
    vol = main.find('GameVolumeSettings.apply(this, getIntent());')
    host = main.find('NativeBridge.createGame()')
    if vol < 0:
        bad.append('MainActivity sets the game volume at start')
    elif not (lang >= 0 and lang < vol and (host < 0 or vol < host)):
        bad.append('volume set next to the game language, before the host is created')
    menu = main[main.find('private void showTouchMenu()'):]
    menu = menu[:menu.find('\n    }\n')]
    if not re.search(r'if \(gameMode\) \{[^}]*GameVolume\.file\(getFilesDir\(\), titleId\)[^}]*GameVolumeSettings\.showInGame\(this, titleId\)', menu, re.S):
        bad.append('four-finger menu has the Sound row, game mode only')
    lib = sources['android/app/src/main/java/org/s2arm/android/LibraryActivity.java']
    if 'GameVolumeSettings.showLibrary(this, titleId, () -> showVolume(titleId))' not in lib:
        bad.append('library button opens the slider for the centred game')
    if not re.search(r'volumeTitle = null;\s*volumeRow\.setVisible\(false\);', lib):
        bad.append('library button hidden when no game is centred')
    if 'showVolume(titleId);' not in lib:
        bad.append('library panel reads the volume of the centred game')
    if 'static native void setGameVolume(int percent);' not in sources['android/app/src/main/java/org/s2arm/android/NativeBridge.java']:
        bad.append('NativeBridge declares setGameVolume')
    if not re.search(r'Java_org_s2arm_android_NativeBridge_setGameVolume\(JNIEnv \*, jclass, jint percent\) \{\s*S2A_AudioSetVolume\(', sources['android/native/bridge.cpp']):
        bad.append('bridge.cpp implements setGameVolume with S2A_AudioSetVolume')
    if not re.search(r'^\s*\.\./runtime/src/game_volume\.c\s*$', sources['android/core-link/LinkSources.cmake'], re.M):
        bad.append('game_volume.c in the single-library link list')
    if re.search(r'^runtime/src/game_volume\.c\t', sources['docs/安卓接入矩阵_例外.tsv'], re.M):
        bad.append('game_volume.c no longer an Android exception')
    if '[DllImport(Lib)] public static extern int s2a_audio_volume();' not in sources['android/cs/audio/AAudioSink.cs']:
        bad.append('C# binds s2a_audio_volume')
    session = sources['android/cs/audio/AAudioHardwareDeviceSession.cs']
    if 'Math.Clamp(_volume * _driver.Volume * GameVolume(), 0f, 1f)' not in session or 'AAudioSink.s2a_audio_volume()' not in session:
        bad.append('session multiplies by the game volume')
    if session.count('s2a_aaudio_set_volume(') != 1 or not re.search(r'private void FeedLocked\(\)\s*\{\s*ApplyVolumeLocked\(\);', session):
        bad.append('volume set in one place, before every ring write')
    return bad


WIRED = ['android/app/src/main/java/org/s2arm/android/MainActivity.java', 'android/app/src/main/java/org/s2arm/android/LibraryActivity.java',
         'android/app/src/main/java/org/s2arm/android/NativeBridge.java', 'android/native/bridge.cpp', 'android/core-link/LinkSources.cmake',
         'docs/安卓接入矩阵_例外.tsv', 'android/cs/audio/AAudioSink.cs', 'android/cs/audio/AAudioHardwareDeviceSession.cs']


class GameVolumeSettingsTest(unittest.TestCase):
    def test_settings_probe(self):
        rc, out = compile_and_run()
        self.assertEqual(rc, 0, out)
        self.assertIn('PROBE PASS', out)

    def test_wiring(self):
        self.assertEqual(wiring({k: read(k) for k in WIRED}), [])

    def test_negative_controls(self):
        print('【负对照开始】')
        settings = (JAVA / 'GameVolumeSettings.java').read_text(encoding='utf-8')
        # 一：起局 100 也设
        broken = settings.replace('if (value == null) return;', 'if (value == null) value = "100";')
        self.assertNotEqual(broken, settings)
        rc, out = compile_and_run({'GameVolumeSettings.java': broken})
        self.assertNotEqual(rc, 0)
        self.assertIn('never set: no env', out)   # 没设过就是 100：第一项就红
        print('负对照一（起局 100 也设）：红在「never set: no env」')
        # 二：局内选了不调 JNI
        broken = settings.replace('NativeBridge.setGameVolume(v);', '')
        self.assertNotEqual(broken, settings)
        rc, out = compile_and_run({'GameVolumeSettings.java': broken})
        self.assertNotEqual(rc, 0)
        self.assertIn('live: JNI 25', out)
        print('负对照二（局内选了不调 JNI）：红在「live: JNI 25」')
        sources = {k: read(k) for k in WIRED}
        # 三：MainActivity 不设
        main = 'android/app/src/main/java/org/s2arm/android/MainActivity.java'
        s = dict(sources); s[main] = s[main].replace('GameVolumeSettings.apply(this, getIntent());', '')
        self.assertEqual(wiring(s), ['MainActivity sets the game volume at start'])
        print('负对照三（MainActivity 不设）：红在「MainActivity sets the game volume at start」')
        # 四：单库名单里没有 game_volume.c
        link = 'android/core-link/LinkSources.cmake'
        s = dict(sources); s[link] = s[link].replace('        ../runtime/src/game_volume.c\n', '')
        self.assertEqual(wiring(s), ['game_volume.c in the single-library link list'])
        print('负对照四（单库名单里没有 game_volume.c）：红在「game_volume.c in the single-library link list」')
        print('【负对照结束】')


if __name__ == '__main__':
    sys.exit(0 if unittest.main(exit=False, verbosity=1).result.wasSuccessful() else 1)

// Diagnostics: a session marker that survives a crash and system crash logs delivered by hiAppEvent.
// Nothing here reads save data.
import { fileIo as fs } from '@kit.CoreFileKit';
import { hiAppEvent } from '@kit.PerformanceAnalysisKit';

export interface SessionInfo { key: string; title: string; titleId: string; mode: string; started: number; }

const ACTIVE = '/session-active.json';
const LAST = '/session-last.json';

function writeText(path: string, text: string): void {
  const file = fs.openSync(path + '.tmp', fs.OpenMode.CREATE | fs.OpenMode.WRITE_ONLY | fs.OpenMode.TRUNC);
  try { fs.writeSync(file.fd, text); } finally { fs.closeSync(file); }
  fs.renameSync(path + '.tmp', path);
}

export function markSessionStart(files: string, info: SessionInfo): void {
  try { writeText(files + ACTIVE, JSON.stringify(info)); } catch (error) { console.error('S2Arm session marker not written'); }
}
// A normal return to the library (or a reported failure) clears the marker; a crash leaves it behind.
export function markSessionEnd(files: string): void {
  try { if (fs.accessSync(files + ACTIVE)) fs.unlinkSync(files + ACTIVE); } catch (error) { /* keep going */ }
}
export function takeUnfinishedSession(files: string): SessionInfo | undefined {
  try {
    if (!fs.accessSync(files + ACTIVE)) return undefined;
    const info = JSON.parse(fs.readTextSync(files + ACTIVE)) as SessionInfo;
    fs.renameSync(files + ACTIVE, files + LAST);
    return info;
  } catch (error) { return undefined; }
}

// System crash logs (signals the engine could not report itself) arrive on the next launch.
export function installCrashWatcher(files: string): void {
  try {
    hiAppEvent.addWatcher({
      name: 's2arm_crash',
      appEventFilters: [{ domain: hiAppEvent.domain.OS, names: [hiAppEvent.event.APP_CRASH] }],
      onReceive: (domain: string, groups: Array<hiAppEvent.AppEventGroup>) => {
        const dir = files + '/crash';
        try { if (!fs.accessSync(dir)) fs.mkdirSync(dir); } catch (error) { return; }
        for (const group of groups) {
          for (const info of group.appEventInfos) {
            const logs = info.params['external_log'] as string[] | undefined;
            const stamp = Date.now().toString();
            if (!Array.isArray(logs)) {
              try { writeText(dir + '/crash-' + stamp + '.log', JSON.stringify(info.params)); } catch (error) { /* ignore */ }
              continue;
            }
            logs.forEach((source: string, index: number) => {
              try { fs.copyFileSync(source, dir + '/crash-' + stamp + '-' + index.toString() + '.log'); }
              catch (error) { console.error('S2Arm crash log copy failed'); }
            });
          }
        }
      }
    });
  } catch (error) { console.error('S2Arm crash watcher unavailable'); }
}

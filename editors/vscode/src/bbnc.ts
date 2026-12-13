// bbnc 찾기와 실행. vscode에 기대지 않아 Node만으로 테스트한다.
import * as cp from "child_process";
import * as fs from "fs";
import * as path from "path";

/** 설계 5.2 순서: 설정 → PATH → 기본 설치 위치 (설치 직후에는 VS Code가 새 PATH를 모른다) */
export function findBbnc(
  setting: string,
  env: NodeJS.ProcessEnv,
  platform: NodeJS.Platform,
  exists: (p: string) => boolean,
): string | undefined {
  if (setting) return setting;
  const win = platform === "win32";
  const p = win ? path.win32 : path.posix;
  const exe = win ? "bbnc.exe" : "bbnc";
  const pathVar = env.PATH ?? env.Path ?? "";
  for (const dir of pathVar.split(win ? ";" : ":")) {
    if (!dir) continue;
    const f = p.join(dir, exe);
    if (exists(f)) return f;
  }
  const home = win ? env.LOCALAPPDATA : env.HOME;
  if (home) {
    const f = win ? p.join(home, "Programs", "bibian", "bin", exe) : p.join(home, ".local", "bin", exe);
    if (exists(f)) return f;
  }
  return undefined;
}

export function fileExists(p: string): boolean {
  try {
    return fs.statSync(p).isFile();
  } catch {
    return false;
  }
}

export interface RunResult {
  stdout: string;
  stderr: string;
  code: number;
  timedOut: boolean;
}

/** bbnc를 실행하고 stdin으로 text를 보낸다. 취소하면 프로세스를 끝낸다 */
export function runBbnc(
  bbnc: string,
  args: string[],
  input: string,
  cwd: string,
  timeoutMs: number,
): { result: Promise<RunResult>; cancel: () => void } {
  const child = cp.spawn(bbnc, args, { cwd, windowsHide: true });
  let stdout = "";
  let stderr = "";
  let timedOut = false;
  child.stdout.setEncoding("utf8").on("data", (d: string) => (stdout += d));
  child.stderr.setEncoding("utf8").on("data", (d: string) => (stderr += d));
  const timer = setTimeout(() => {
    timedOut = true;
    child.kill();
  }, timeoutMs);
  const result = new Promise<RunResult>((resolve) => {
    child.on("error", (e) => {
      clearTimeout(timer);
      resolve({ stdout, stderr: stderr + String(e), code: -1, timedOut });
    });
    child.on("close", (code) => {
      clearTimeout(timer);
      resolve({ stdout, stderr, code: code ?? -1, timedOut });
    });
  });
  child.stdin.on("error", () => {}); // 프로세스가 먼저 끝나면 EPIPE: 결과는 close가 알린다
  child.stdin.end(input, "utf8");
  return { result, cancel: () => child.kill() };
}

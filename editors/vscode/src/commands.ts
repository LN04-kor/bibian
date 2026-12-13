// 터미널에 보낼 명령 문자열. vscode에 기대지 않는다 (Node만으로 테스트).

export type ShellKind = "posix" | "powershell" | "cmd";

const RAW = "https://raw.githubusercontent.com/LN04-kor/bibian/release";

/** VS Code의 기본 셸 경로로 인용 방식을 고른다 */
export function shellKind(shellPath: string, platform: NodeJS.Platform): ShellKind {
  const s = shellPath.toLowerCase();
  if (s.includes("pwsh") || s.includes("powershell")) return "powershell";
  if (s.endsWith("cmd.exe") || s === "cmd") return "cmd";
  if (!s && platform === "win32") return "powershell";
  return "posix";
}

function quote(s: string, kind: ShellKind): string {
  if (kind === "posix") return `'${s.replace(/'/g, "'\\''")}'`;
  if (kind === "powershell") return `'${s.replace(/'/g, "''")}'`;
  return `"${s}"`;
}

/** bbnc와 인자들 (인자는 그대로, 파일 경로만 인용) */
export function bbncCommandLine(bbnc: string, args: string, kind: ShellKind): string {
  const cmd = `${quote(bbnc, kind)} ${args}`;
  return kind === "powershell" ? `& ${cmd}` : cmd;
}

export function runCommandLine(bbnc: string, file: string, kind: ShellKind): string {
  return bbncCommandLine(bbnc, `run ${quote(file, kind)}`, kind);
}

export function cdCommandLine(dir: string, kind: ShellKind): string {
  return kind === "cmd" ? `cd /d ${quote(dir, kind)}` : `cd ${quote(dir, kind)}`;
}

/** 설계 5.2의 공식 설치 명령 (C 컴파일러 설치까지 묻지 않고 진행) */
export function installCommandLine(platform: NodeJS.Platform): string {
  if (platform === "win32") return `$env:BIBIAN_YES=1; irm ${RAW}/install.ps1 | iex`;
  return `curl -fsSL ${RAW}/install.sh | sh -s -- -y`;
}

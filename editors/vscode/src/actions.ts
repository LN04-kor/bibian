// 실행, 설치, 설치 확인 (VS Code 터미널에 보이게 실행한다)
import * as path from "path";
import * as vscode from "vscode";
import { bbncCommandLine, cdCommandLine, installCommandLine, runCommandLine, shellKind } from "./commands";

const INSTALL_WAIT_MS = 15 * 60 * 1000;

function terminal(name: string, shellPath?: string): vscode.Terminal {
  const old = vscode.window.terminals.find((t) => t.name === name && t.exitStatus === undefined);
  return old ?? vscode.window.createTerminal({ name, shellPath });
}

export async function runFile(bbnc: string | undefined, onMissing: () => void): Promise<void> {
  const ed = vscode.window.activeTextEditor;
  if (!ed || ed.document.languageId !== "bibian") {
    void vscode.window.showWarningMessage("Open a .bbn file to run it.");
    return;
  }
  if (!bbnc) {
    onMissing();
    return;
  }
  const doc = ed.document;
  if (doc.isUntitled) {
    void vscode.window.showWarningMessage("Save the file first (bbnc runs files from disk).");
    return;
  }
  if (doc.isDirty && !(await doc.save())) return;
  const kind = shellKind(vscode.env.shell, process.platform);
  const t = terminal("Bibian");
  t.show(true);
  t.sendText(cdCommandLine(path.dirname(doc.uri.fsPath), kind)); // 프로그램이 자기 폴더의 파일을 상대 경로로 열 수 있게
  t.sendText(runCommandLine(bbnc, doc.uri.fsPath, kind));
}

export function checkInstallation(bbnc: string | undefined, onMissing: () => void): void {
  if (!bbnc) {
    onMissing();
    return;
  }
  const kind = shellKind(vscode.env.shell, process.platform);
  const t = terminal("Bibian");
  t.show(true);
  t.sendText(bbncCommandLine(bbnc, "doctor", kind));
}

/** bbnc가 없을 때의 안내. 한 세션에 한 번만 저절로 뜬다 (명령으로는 언제든) */
export class Installer {
  private asked = false;
  private waiting: NodeJS.Timeout | undefined;

  constructor(
    private readonly find: () => string | undefined,
    private readonly onFound: () => void,
  ) {}

  async offer(force = false): Promise<void> {
    if (this.asked && !force) return;
    this.asked = true;
    const pick = await vscode.window.showWarningMessage(
      "The Bibian compiler (bbnc) was not found. Install bbnc and a C compiler now?",
      "Install",
      "Choose bbnc…",
      "Later",
    );
    if (pick === "Install") this.install();
    else if (pick === "Choose bbnc…") await this.choose();
  }

  install(): void {
    // Windows: 설치 스크립트는 PowerShell용. 사용자의 기본 셸과 상관없이 PowerShell 터미널에서
    const shell = process.platform === "win32" ? "powershell.exe" : undefined;
    const t = vscode.window.createTerminal({ name: "Bibian Install", shellPath: shell });
    t.show();
    t.sendText(installCommandLine(process.platform));
    this.waitForBbnc();
  }

  private async choose(): Promise<void> {
    const r = await vscode.window.showOpenDialog({ canSelectMany: false, openLabel: "Use this bbnc" });
    if (!r || r.length === 0) return;
    await vscode.workspace
      .getConfiguration("bibian")
      .update("bbncPath", r[0].fsPath, vscode.ConfigurationTarget.Global);
    if (this.find()) this.onFound();
  }

  /** 설치가 끝나 bbnc가 기본 위치에 생기면 알리고 다시 검사한다 */
  private waitForBbnc(): void {
    clearInterval(this.waiting);
    const start = Date.now();
    this.waiting = setInterval(() => {
      if (this.find()) {
        clearInterval(this.waiting);
        void vscode.window.showInformationMessage("Bibian is installed. Checking open files.");
        this.onFound();
      } else if (Date.now() - start > INSTALL_WAIT_MS) {
        clearInterval(this.waiting);
      }
    }, 3000);
  }

  dispose(): void {
    clearInterval(this.waiting);
  }
}

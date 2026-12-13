// 열린 .bbn 문서를 bbnc check --json --stdin으로 검사해 진단으로 보인다.
import * as path from "path";
import * as vscode from "vscode";
import { runBbnc } from "./bbnc";
import { BbnDiag, parseCheckOutput, Sequencer, toUtf16Col } from "./diagnostics";

const DELAY_MS = 500;
const TIMEOUT_MS = 2000;
const ERRORS_DOC = "https://github.com/LN04-kor/bibian/blob/release/docs/ERRORS.md";

export class Checker implements vscode.Disposable {
  private readonly diags = vscode.languages.createDiagnosticCollection("bibian");
  private readonly seq = new Sequencer();
  private readonly timers = new Map<string, NodeJS.Timeout>();
  private readonly running = new Map<string, () => void>();
  /** 이 검사가 진단을 붙인 파일 (use로 가져온 파일 포함): 다음 검사 때 지운다 */
  private readonly touched = new Map<string, Set<string>>();

  constructor(
    private readonly bbnc: () => string | undefined,
    private readonly log: vscode.OutputChannel,
    private readonly status: (problem: string | undefined) => void,
  ) {}

  /** 입력 중: 잠시 멈추면 검사 */
  schedule(doc: vscode.TextDocument): void {
    if (!this.wanted(doc)) return;
    const key = doc.uri.toString();
    clearTimeout(this.timers.get(key));
    this.timers.set(key, setTimeout(() => void this.run(doc), DELAY_MS));
  }

  async run(doc: vscode.TextDocument): Promise<void> {
    if (!this.wanted(doc)) return;
    const key = doc.uri.toString();
    clearTimeout(this.timers.get(key));
    const bbnc = this.bbnc();
    if (!bbnc) return; // 설치 안내는 extension.ts가 한다
    this.running.get(key)?.();
    const n = this.seq.next(key);
    const file = doc.uri.fsPath;
    const job = runBbnc(bbnc, ["check", "--json", "--stdin", file], doc.getText(), path.dirname(file), TIMEOUT_MS);
    this.running.set(key, job.cancel);
    const r = await job.result;
    if (!this.seq.isLatest(key, n)) return; // 더 새 검사가 있다
    this.running.delete(key);
    if (r.timedOut) {
      this.status(`bbnc check took more than ${TIMEOUT_MS / 1000}s`);
      return;
    }
    const out = parseCheckOutput(r.stdout, r.code);
    if ("error" in out) {
      // 진단은 지우지 않는다: bbnc가 잘못 불렸거나 실패했을 뿐 코드가 고쳐진 것은 아니다
      this.log.appendLine(`[check] ${file}: ${out.error}\n${r.stderr.trim()}`);
      this.status("bbnc check failed (see Output > Bibian)");
      return;
    }
    this.status(undefined);
    this.apply(key, doc, out.diags, out.hidden);
  }

  clear(doc: vscode.TextDocument): void {
    const key = doc.uri.toString();
    clearTimeout(this.timers.get(key));
    this.running.get(key)?.();
    this.seq.forget(key);
    for (const u of this.touched.get(key) ?? []) this.diags.delete(vscode.Uri.parse(u));
    this.touched.delete(key);
  }

  dispose(): void {
    for (const t of this.timers.values()) clearTimeout(t);
    for (const c of this.running.values()) c();
    this.diags.dispose();
  }

  private wanted(doc: vscode.TextDocument): boolean {
    return doc.languageId === "bibian" && doc.uri.scheme === "file"; // 저장 안 한 새 문서(untitled)는 경로가 없다
  }

  private apply(key: string, doc: vscode.TextDocument, list: BbnDiag[], hidden: number): void {
    const byFile = new Map<string, vscode.Diagnostic[]>();
    const main = doc.uri.toString();
    byFile.set(main, []);
    for (const d of list) {
      const uri = path.resolve(path.dirname(doc.uri.fsPath), d.file) === doc.uri.fsPath ? doc.uri : vscode.Uri.file(path.resolve(path.dirname(doc.uri.fsPath), d.file));
      const k = uri.toString();
      if (!byFile.has(k)) byFile.set(k, []);
      byFile.get(k)!.push(this.toDiagnostic(uri.toString() === main ? doc : undefined, d));
    }
    if (hidden > 0) {
      const info = new vscode.Diagnostic(
        new vscode.Range(0, 0, 0, 0),
        `${hidden} more error line${hidden === 1 ? "" : "s"} not shown (bbnc shows the first 50)`,
        vscode.DiagnosticSeverity.Information,
      );
      byFile.get(main)!.push(info);
    }
    for (const u of this.touched.get(key) ?? []) if (!byFile.has(u)) this.diags.delete(vscode.Uri.parse(u));
    for (const [u, ds] of byFile) this.diags.set(vscode.Uri.parse(u), ds);
    this.touched.set(key, new Set(byFile.keys()));
  }

  private toDiagnostic(doc: vscode.TextDocument | undefined, d: BbnDiag): vscode.Diagnostic {
    const line = Math.max(0, d.line - 1);
    const endLine = Math.max(line, d.endLine - 1);
    const text = (l: number) => (doc && l < doc.lineCount ? doc.lineAt(l).text : "");
    const start = new vscode.Position(line, doc ? toUtf16Col(text(line), d.col) : d.col - 1);
    let end = new vscode.Position(endLine, doc ? toUtf16Col(text(endLine), d.endCol) : d.endCol - 1);
    if (!end.isAfter(start)) end = start.translate(0, 1); // 빈 범위는 밑줄이 안 보인다
    const diag = new vscode.Diagnostic(
      new vscode.Range(start, end),
      d.message,
      d.severity === "error" ? vscode.DiagnosticSeverity.Error : vscode.DiagnosticSeverity.Warning,
    );
    diag.source = "bbnc";
    diag.code = { value: d.code, target: vscode.Uri.parse(ERRORS_DOC) };
    return diag;
  }
}

// bbnc check --json 결과 해석. vscode에 기대지 않는다 (Node만으로 테스트).

export interface BbnDiag {
  file: string;
  line: number;
  col: number;
  endLine: number;
  endCol: number;
  severity: "error" | "warning";
  code: string;
  message: string;
}

export type CheckOutput = { diags: BbnDiag[]; hidden: number } | { error: string };

/** 종료 코드 0·1이고 모양이 맞을 때만 결과. 그 밖(2 명령 잘못, 3 메모리 부족, JSON 아님)은 오류 */
export function parseCheckOutput(stdout: string, exitCode: number): CheckOutput {
  if (exitCode !== 0 && exitCode !== 1) return { error: `bbnc exited with code ${exitCode}` };
  let v: unknown;
  try {
    v = JSON.parse(stdout);
  } catch {
    return { error: "bbnc did not print JSON" };
  }
  const o = v as { diagnostics?: unknown; hidden?: unknown };
  if (!o || !Array.isArray(o.diagnostics) || typeof o.hidden !== "number") return { error: "unexpected JSON from bbnc" };
  return { diags: o.diagnostics as BbnDiag[], hidden: o.hidden };
}

/** bbnc의 열(1부터, 문자 단위) → VS Code의 열(0부터, UTF-16 단위) */
export function toUtf16Col(lineText: string, codePointCol: number): number {
  let units = 0;
  let cps = 1;
  for (const ch of lineText) {
    if (cps >= codePointCol) return units;
    units += ch.length;
    cps++;
  }
  return units;
}

/** 문서마다 마지막으로 시작한 검사만 결과를 쓴다 (늦게 끝난 옛 검사가 새 결과를 덮지 않게) */
export class Sequencer {
  private last = new Map<string, number>();
  private n = 0;
  next(key: string): number {
    this.n++;
    this.last.set(key, this.n);
    return this.n;
  }
  isLatest(key: string, seq: number): boolean {
    return this.last.get(key) === seq;
  }
  forget(key: string): void {
    this.last.delete(key);
  }
}

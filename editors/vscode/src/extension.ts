import * as vscode from "vscode";
import { fileExists, findBbnc } from "./bbnc";
import { Checker } from "./checker";

let checker: Checker | undefined;

/** 설정·PATH·기본 설치 위치 순으로 bbnc를 찾는다 (설치 직후에도 찾도록 매번) */
export function currentBbnc(): string | undefined {
  const setting = vscode.workspace.getConfiguration("bibian").get<string>("bbncPath", "");
  return findBbnc(setting, process.env, process.platform, fileExists);
}

export function activate(ctx: vscode.ExtensionContext): void {
  const log = vscode.window.createOutputChannel("Bibian");
  const bar = vscode.window.createStatusBarItem(vscode.StatusBarAlignment.Left, 0);
  bar.command = "workbench.action.output.toggleOutput";
  const status = (problem: string | undefined) => {
    if (problem) {
      bar.text = "$(warning) Bibian";
      bar.tooltip = problem;
      bar.show();
    } else {
      bar.hide();
    }
  };
  checker = new Checker(currentBbnc, log, status);
  const onType = () => vscode.workspace.getConfiguration("bibian").get<boolean>("checkOnType", true);
  ctx.subscriptions.push(
    log,
    bar,
    checker,
    vscode.workspace.onDidOpenTextDocument((d) => void checker!.run(d)),
    vscode.workspace.onDidSaveTextDocument((d) => void checker!.run(d)),
    vscode.workspace.onDidChangeTextDocument((e) => {
      if (onType()) checker!.schedule(e.document);
    }),
    vscode.workspace.onDidCloseTextDocument((d) => checker!.clear(d)),
  );
  for (const d of vscode.workspace.textDocuments) void checker.run(d);
}

export function deactivate(): void {
  checker = undefined;
}

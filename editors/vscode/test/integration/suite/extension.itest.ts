import * as assert from "assert";
import * as path from "path";
import * as vscode from "vscode";

const fixtures = path.resolve(__dirname, "..", "..", "..", "..", "test", "fixtures");

async function diagnosticsFor(uri: vscode.Uri, want: (n: number) => boolean): Promise<vscode.Diagnostic[]> {
  const until = Date.now() + 15000;
  for (;;) {
    const d = vscode.languages.getDiagnostics(uri);
    if (want(d.length) || Date.now() > until) return d;
    await new Promise((r) => setTimeout(r, 200));
  }
}

describe("bibian extension", () => {
  before(async () => {
    const bbnc = process.env.BBNC;
    assert.ok(bbnc, "set BBNC to the bbnc to test");
    await vscode.workspace.getConfiguration("bibian").update("bbncPath", bbnc, vscode.ConfigurationTarget.Global);
  });

  it("marks an unknown name", async () => {
    const doc = await vscode.workspace.openTextDocument(path.join(fixtures, "bad.bbn"));
    await vscode.window.showTextDocument(doc);
    assert.strictEqual(doc.languageId, "bibian");
    const d = await diagnosticsFor(doc.uri, (n) => n > 0);
    assert.strictEqual(d.length, 1);
    assert.strictEqual(d[0].severity, vscode.DiagnosticSeverity.Error);
    assert.strictEqual((d[0].code as { value: string }).value, "R0002");
    assert.strictEqual(d[0].range.start.line, 3);
    assert.strictEqual(d[0].range.start.character, 16);
  });

  it("checks unsaved text and clears when fixed", async () => {
    const doc = await vscode.workspace.openTextDocument(path.join(fixtures, "bad.bbn"));
    const ed = await vscode.window.showTextDocument(doc);
    const original = doc.lineAt(3).text;
    await ed.edit((e) => e.replace(doc.lineAt(3).range, '    io::PrintLn("fixed")'));
    const d = await diagnosticsFor(doc.uri, (n) => n === 0);
    assert.strictEqual(d.length, 0);
    // Put the line back with the public edit API (internal command names change between releases).
    await ed.edit((e) => e.replace(doc.lineAt(3).range, original));
    assert.strictEqual(doc.isDirty, false);
  });

  it("a clean file has no diagnostics", async () => {
    const doc = await vscode.workspace.openTextDocument(path.join(fixtures, "ok.bbn"));
    await vscode.window.showTextDocument(doc);
    await new Promise((r) => setTimeout(r, 1500));
    assert.strictEqual(vscode.languages.getDiagnostics(doc.uri).length, 0);
  });
});

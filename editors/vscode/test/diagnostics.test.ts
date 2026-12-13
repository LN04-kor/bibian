import * as assert from "assert";
import { parseCheckOutput, toUtf16Col, Sequencer } from "../src/diagnostics";
import { findBbnc } from "../src/bbnc";

describe("parseCheckOutput", () => {
  const one =
    '{"diagnostics": [\n  {"file": "a.bbn", "line": 4, "col": 17, "endLine": 4, "endCol": 18, "severity": "error", "code": "R0002", "message": "unknown name \'y\'"}\n], "hidden": 2}\n';

  it("reads diagnostics and hidden count", () => {
    const r = parseCheckOutput(one, 1);
    assert.ok("diags" in r);
    assert.strictEqual(r.diags.length, 1);
    assert.deepStrictEqual(r.diags[0], {
      file: "a.bbn", line: 4, col: 17, endLine: 4, endCol: 18, severity: "error", code: "R0002", message: "unknown name 'y'",
    });
    assert.strictEqual(r.hidden, 2);
  });

  it("clean file", () => {
    const r = parseCheckOutput('{"diagnostics": [], "hidden": 0}\n', 0);
    assert.ok("diags" in r && r.diags.length === 0);
  });

  it("exit code 2 or 3 or non-JSON output is an error, not an empty result", () => {
    assert.ok("error" in parseCheckOutput("", 2));
    assert.ok("error" in parseCheckOutput("error: unknown option '--json'", 2));
    assert.ok("error" in parseCheckOutput('{"diagnostics": []}', 3));
    assert.ok("error" in parseCheckOutput("not json", 1));
    assert.ok("error" in parseCheckOutput('{"other": 1}', 0));
  });
});

describe("toUtf16Col", () => {
  it("1-based code points to 0-based UTF-16", () => {
    assert.strictEqual(toUtf16Col("abc", 1), 0);
    assert.strictEqual(toUtf16Col("abc", 3), 2);
    assert.strictEqual(toUtf16Col("가나다x", 4), 3); // 한글은 BMP: 한 칸
    assert.strictEqual(toUtf16Col("a😀b", 3), 3); // 이모지는 UTF-16 두 칸
    assert.strictEqual(toUtf16Col("ab", 9), 2); // 줄 끝을 넘으면 줄 끝
  });
});

describe("Sequencer", () => {
  it("only the latest run for a document counts", () => {
    const s = new Sequencer();
    const a = s.next("f");
    const b = s.next("f");
    assert.strictEqual(s.isLatest("f", a), false);
    assert.strictEqual(s.isLatest("f", b), true);
    const c = s.next("g");
    assert.strictEqual(s.isLatest("g", c), true);
  });
});

describe("findBbnc", () => {
  const none = () => false;
  it("setting wins", () => {
    assert.strictEqual(findBbnc("/opt/bbnc", { PATH: "/usr/bin" }, "linux", () => true), "/opt/bbnc");
  });
  it("then PATH", () => {
    const has = (p: string) => p === "/usr/local/bin/bbnc";
    assert.strictEqual(findBbnc("", { PATH: "/usr/bin:/usr/local/bin" }, "linux", has), "/usr/local/bin/bbnc");
  });
  it("then the default install folder", () => {
    const has = (p: string) => p === "/home/u/.local/bin/bbnc";
    assert.strictEqual(findBbnc("", { PATH: "/usr/bin", HOME: "/home/u" }, "linux", has), "/home/u/.local/bin/bbnc");
    const win = "C:\\Users\\u\\AppData\\Local\\Programs\\bibian\\bin\\bbnc.exe";
    assert.strictEqual(
      findBbnc("", { Path: "C:\\Windows", LOCALAPPDATA: "C:\\Users\\u\\AppData\\Local" }, "win32", (p: string) => p === win),
      win,
    );
  });
  it("nothing found", () => {
    assert.strictEqual(findBbnc("", { PATH: "/usr/bin", HOME: "/h" }, "linux", none), undefined);
  });
});

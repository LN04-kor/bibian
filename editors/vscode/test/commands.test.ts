import * as assert from "assert";
import { cdCommandLine, installCommandLine, runCommandLine, shellKind } from "../src/commands";

describe("runCommandLine", () => {
  it("posix shells quote with single quotes", () => {
    assert.strictEqual(runCommandLine("/home/u/.local/bin/bbnc", "/w/my game/main.bbn", "posix"),
      "'/home/u/.local/bin/bbnc' run '/w/my game/main.bbn'");
    assert.strictEqual(runCommandLine("bbnc", "/w/it's.bbn", "posix"), "'bbnc' run '/w/it'\\''s.bbn'");
  });
  it("PowerShell needs the call operator and doubles single quotes", () => {
    assert.strictEqual(runCommandLine("C:\\b i\\bbnc.exe", "C:\\w\\it's.bbn", "powershell"),
      "& 'C:\\b i\\bbnc.exe' run 'C:\\w\\it''s.bbn'");
  });
  it("cmd uses double quotes", () => {
    assert.strictEqual(runCommandLine("C:\\b\\bbnc.exe", "C:\\my game\\a.bbn", "cmd"),
      "\"C:\\b\\bbnc.exe\" run \"C:\\my game\\a.bbn\"");
  });
});

describe("installCommandLine", () => {
  it("uses the official install scripts with yes", () => {
    assert.strictEqual(installCommandLine("linux"),
      "curl -fsSL https://raw.githubusercontent.com/LN04-kor/bibian/release/install.sh | sh -s -- -y");
    assert.strictEqual(installCommandLine("darwin"), installCommandLine("linux"));
    assert.strictEqual(installCommandLine("win32"),
      "$env:BIBIAN_YES=1; irm https://raw.githubusercontent.com/LN04-kor/bibian/release/install.ps1 | iex");
  });
});

describe("cdCommandLine and shellKind", () => {
  it("cd per shell", () => {
    assert.strictEqual(cdCommandLine("/w/my game", "posix"), "cd '/w/my game'");
    assert.strictEqual(cdCommandLine("D:\\w", "cmd"), 'cd /d "D:\\w"');
  });
  it("detects the shell", () => {
    assert.strictEqual(shellKind("C:\\Windows\\System32\\WindowsPowerShell\\v1.0\\powershell.exe", "win32"), "powershell");
    assert.strictEqual(shellKind("C:\\Windows\\System32\\cmd.exe", "win32"), "cmd");
    assert.strictEqual(shellKind("/bin/zsh", "darwin"), "posix");
    assert.strictEqual(shellKind("", "win32"), "powershell");
  });
});

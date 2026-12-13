import * as assert from "assert";
import * as fs from "fs";
import * as path from "path";
import * as oniguruma from "vscode-oniguruma";
import * as vsctm from "vscode-textmate";

const root = path.join(__dirname, "..", "..");

async function grammar(): Promise<vsctm.IGrammar> {
  const wasm = fs.readFileSync(path.join(root, "node_modules", "vscode-oniguruma", "release", "onig.wasm"));
  await oniguruma.loadWASM(wasm.buffer.slice(wasm.byteOffset, wasm.byteOffset + wasm.byteLength));
  const registry = new vsctm.Registry({
    onigLib: Promise.resolve({
      createOnigScanner: (s: string[]) => new oniguruma.OnigScanner(s),
      createOnigString: (s: string) => new oniguruma.OnigString(s),
    }),
    loadGrammar: async () =>
      vsctm.parseRawGrammar(fs.readFileSync(path.join(root, "syntaxes", "bibian.tmLanguage.json"), "utf8"), "x.json"),
  });
  const g = await registry.loadGrammar("source.bibian");
  if (!g) throw new Error("grammar did not load");
  return g;
}

/** 한 줄을 토큰으로 나눠 [글자, 가장 안쪽 scope] 목록으로 */
function tokens(g: vsctm.IGrammar, line: string): [string, string][] {
  const r = g.tokenizeLine(line, vsctm.INITIAL);
  return r.tokens.map((t) => [line.slice(t.startIndex, t.endIndex), t.scopes[t.scopes.length - 1]]);
}

function scopeOf(g: vsctm.IGrammar, line: string, text: string): string {
  const hit = tokens(g, line).find(([s]) => s === text);
  assert.ok(hit, `no token '${text}' in ${JSON.stringify(tokens(g, line))}`);
  return hit[1];
}

describe("grammar", () => {
  let g: vsctm.IGrammar;
  before(async () => {
    g = await grammar();
  });

  it("keywords, module paths and calls", () => {
    assert.strictEqual(scopeOf(g, "use std::io", "use"), "keyword.other.bibian");
    assert.strictEqual(scopeOf(g, "    io::PrintLn(x)", "io"), "entity.name.namespace.bibian");
    assert.strictEqual(scopeOf(g, "    io::PrintLn(x)", "PrintLn"), "entity.name.function.bibian");
    assert.strictEqual(scopeOf(g, "    loop range(int i = 0 until n) {", "range"), "keyword.control.loop.bibian");
    assert.strictEqual(scopeOf(g, "    loop range(int i = 0 until n) {", "int"), "support.type.primitive.bibian");
  });

  it("strings, escapes, chars", () => {
    assert.strictEqual(scopeOf(g, 'str s = "a\\nb"', "\\n"), "constant.character.escape.bibian");
    assert.strictEqual(scopeOf(g, 'str s = "a\\qb"', "\\q"), "invalid.illegal.escape.bibian");
    assert.strictEqual(scopeOf(g, "u8 c = 'x'", "x"), "string.quoted.single.bibian");
    // 문자열 안의 // 는 주석이 아니다
    assert.strictEqual(scopeOf(g, 'str u = "http://a"', "http://a"), "string.quoted.double.bibian");
  });

  it("numbers, comments, move, regions", () => {
    assert.strictEqual(scopeOf(g, "int x = 0x1F", "0x1F"), "constant.numeric.hex.bibian");
    assert.strictEqual(scopeOf(g, "int x = 0b1010", "0b1010"), "constant.numeric.binary.bibian");
    assert.strictEqual(scopeOf(g, "float f = 1.5", "1.5"), "constant.numeric.float.bibian");
    assert.strictEqual(scopeOf(g, "int x = 1 // note", "// note"), "comment.line.double-slash.bibian");
    assert.strictEqual(scopeOf(g, "    b <- a", "<-"), "keyword.operator.move.bibian");
    assert.strictEqual(scopeOf(g, "pubSOF", "pubSOF"), "keyword.other.region.bibian");
  });
});

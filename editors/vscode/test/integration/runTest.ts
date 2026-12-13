// 실제 VS Code를 내려받아 확장을 띄우고 suite를 돌린다. BBNC 환경 변수 = 시험할 bbnc 경로.
import * as path from "path";
import { runTests } from "@vscode/test-electron";

async function main(): Promise<void> {
  const ext = path.resolve(__dirname, "..", "..", "..");
  await runTests({
    extensionDevelopmentPath: ext,
    extensionTestsPath: path.resolve(__dirname, "suite", "index"),
    launchArgs: [path.join(ext, "test", "fixtures"), "--disable-extensions"],
  });
}

main().catch((e) => {
  console.error(e);
  process.exit(1);
});

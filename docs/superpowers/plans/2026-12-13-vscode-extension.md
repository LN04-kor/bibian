# VS Code 확장 구현 계획

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** `.bbn` 색칠, 오류·경고 표시, ▶ 실행, bbnc와 C 컴파일러 설치를 하는 VS Code 확장 `bibian.bibian`과 사용 안내서를 0.1.0-beta.2로 낸다.

**Architecture:** 판단은 모두 bbnc가 한다. 확장(TypeScript, 런타임 의존성 없음)은 `bbnc check --json --stdin`의 결과를 진단으로 바꾸고, 실행과 설치는 VS Code 터미널에 명령을 보낸다.

**Tech Stack:** C11 (bbnc), TypeScript 5 + `tsc`, `@types/vscode` ^1.85, `@vscode/test-electron`, `mocha`, `@vscode/vsce`, `ovsx`.

**Spec:** `docs/superpowers/specs/2026-12-13-vscode-extension-design.md`

## Global Constraints

- 확장 폴더 `editors/vscode/`, 이름 `bibian`, publisher `bibian`, 표시 이름 `Bibian`, 버전 `0.1.0`(마켓은 `-beta` 꼴을 받지 않으므로 `--pre-release`로 올린다), `engines.vscode` `^1.85.0`.
- bibian 버전 0.1.0-beta.2 (`CMakeLists.txt` `BIBIAN_PRERELEASE "beta.2"`). 소유자 2026-12-13.
- 확장 런타임 의존성 0개 (devDependencies만).
- 비밀 이름 `OVSX_TOKEN`(등록됨), `VSCE_TOKEN`(없을 수 있음). 제3자 publish action 금지.
- 배포 태그 `vscode-v<버전>`; 태그 버전 ≠ `package.json` 버전이면 실패.
- 설치 명령 문구는 설계 5.2의 것 그대로.
- 입력 검사 지연 500ms, 검사 시간 제한 2000ms. 설정 `bibian.bbncPath`(문자열, 기본 ""), `bibian.checkOnType`(불리언, 기본 true).

## Review Focus

- 저장 안 한 새 파일(Untitled): 경로가 없으므로 검사하지 않고 조용히 넘어간다 → Task 3 테스트.
- 한글·이모지가 있는 줄의 열: 이모지 뒤 오류 밑줄이 한 칸 밀리지 않는다 → Task 3 `toUtf16Col` 테스트.
- bbnc가 JSON이 아닌 것을 출력하거나 종료 코드 2·3: 기존 진단을 지우지 않는다 → Task 3 테스트.
- 경로에 공백이 있는 파일 실행·검사: 따옴표 처리 → Task 4 테스트(`runCommandLine`).
- 같은 파일을 빠르게 연속 편집: 오래된 검사 결과가 새 결과를 덮지 않는다 → Task 3 테스트(순번 비교).

---

### Task 1: `bbnc check --json --stdin <file>`

**Files:** Modify `src/driver/driver.c`, `src/base/source.c`(필요 시 메모리 소스 추가 함수), Test `tests/cli/check_json_stdin.cmake`, `tests/tests.cmake`

**Interfaces:** Produces CLI `bbnc check --json --stdin <file>`: 내용은 stdin, 경로·`use` 기준은 `<file>`. `--stdin`은 `check`에서만.

- [ ] Step 1: 테스트 `cli/check_json_stdin`: 디스크의 `tests/cli/check_json.bbn`과 다른 내용(`io::PrintLn(zz)` 4행)을 stdin으로 주면 결과가 `"line": 4`, `"message": "unknown name 'zz'"`, `"file"`은 인자 경로. 두 번째 테스트: stdin 내용에 `use "missing.bbn"` → 해당 R/P 코드가 인자 파일 기준 폴더로 해석됨.
- [ ] Step 2: 실패 확인 `ctest -R cli/check_json_stdin`.
- [ ] Step 3: 구현. 파일 읽기 대신 stdin 전체를 읽어 같은 SourceMap 항목으로 등록.
- [ ] Step 4: 3 프리셋 통과 (`sh tools/dev.sh test debug|asan|release`).
- [ ] Step 5: 커밋.

### Task 2: 확장 뼈대, 문법 색칠, 언어 설정

**Files:** Create `editors/vscode/{package.json,tsconfig.json,.vscodeignore,README.md,CHANGELOG.md,language-configuration.json,syntaxes/bibian.tmLanguage.json,src/extension.ts}`, `editors/vscode/test/grammar.test.ts`

**Interfaces:** Produces `activate(ctx)`/`deactivate()` in `src/extension.ts`; language id `bibian`, 확장자 `.bbn`.

- [ ] Step 1: 문법 테스트: `vscode-textmate` 없이, 문법 JSON의 정규식을 Node로 적용해 `use std::io`의 `use`=keyword, `"a\n"`의 `\n`=escape, `0x1F`=number, `// x`=comment, `<-`=operator 범위를 확인.
- [ ] Step 2: 실패 확인 `npm test` (editors/vscode).
- [ ] Step 3: 문법·언어 설정 작성. 키워드 목록은 `src/lex`의 키워드 표에서 그대로 가져온다.
- [ ] Step 4: 통과 확인, `npx vsce package`가 .vsix 생성.
- [ ] Step 5: 커밋.

### Task 3: 진단

**Files:** Create `editors/vscode/src/{bbnc.ts,diagnostics.ts}`, tests `editors/vscode/test/{diagnostics.test.ts,bbnc.test.ts}`

**Interfaces:**
- `findBbnc(cfgPath: string, env: NodeJS.ProcessEnv, platform: NodeJS.Platform, exists: (p: string) => boolean): string | undefined` (설계 순서 1→3)
- `parseCheckOutput(stdout: string, exitCode: number): {diags: BbnDiag[], hidden: number} | {error: string}`
- `toUtf16Col(lineText: string, codePointCol: number): number` (1부터 → 0부터 UTF-16)
- `class Checker { schedule(doc, delayMs) ; runNow(doc) }` – 문서별 순번, 이전 프로세스 kill, 2000ms 제한

- [ ] Step 1: 테스트: `parseCheckOutput` 정상/빈/잘못된 JSON/종료 코드 2; `toUtf16Col("a😀b", 3) === 3`; `findBbnc` 순서(설정 > PATH > 기본 위치, Windows `%LOCALAPPDATA%\Programs\bibian\bin\bbnc.exe`); 오래된 순번 결과 무시; Untitled 문서 건너뜀.
- [ ] Step 2: 실패 확인.
- [ ] Step 3: 구현, `extension.ts`에서 열기·저장·변경(500ms) 연결, 코드 링크는 `https://github.com/LN04-kor/bibian/blob/release/docs/ERRORS.md`.
- [ ] Step 4: 통과 확인.
- [ ] Step 5: 커밋.

### Task 4: 실행과 설치

**Files:** Create `editors/vscode/src/{run.ts,install.ts}`, tests `editors/vscode/test/{run.test.ts,install.test.ts}`, Modify `package.json`(명령 `bibian.run`, `bibian.install`, `bibian.checkInstallation`, 편집기 제목 ▶ 메뉴)

**Interfaces:**
- `runCommandLine(bbnc: string, file: string, shell: 'posix'|'powershell'|'cmd'): string`
- `installCommandLine(platform: NodeJS.Platform): string` (설계 문구 그대로)

- [ ] Step 1: 테스트: 공백 경로 인용(셸 3종), 플랫폼별 설치 명령 문자열.
- [ ] Step 2: 실패 확인.
- [ ] Step 3: 구현. 실행 전 저장, "Bibian" 터미널 재사용; bbnc 없을 때 알림 [설치][경로 지정][나중에]; 터미널 닫힘 후 `findBbnc` 다시.
- [ ] Step 4: 통과 확인.
- [ ] Step 5: 커밋.

### Task 5: 통합 테스트와 CI

**Files:** Create `editors/vscode/test/integration/{runTest.ts,suite/index.ts,suite/extension.test.ts}`, `editors/vscode/test/fixtures/{bad.bbn,ok.bbn}`, `.github/workflows/vscode.yml`

- [ ] Step 1: 통합 테스트: CI가 빌드한 bbnc를 `bibian.bbncPath`로 주고 `bad.bbn`을 열면 5초 안에 R0002 진단 1개, `ok.bbn`은 0개.
- [ ] Step 2: 로컬 실패 확인(구현 전 상태에서) 후 통과 확인 (`xvfb-run -a npm run test:integration`).
- [ ] Step 3: `vscode.yml`: push/PR(`editors/vscode/**`, `src/**`)에서 bbnc 빌드 → npm ci → 단위·통합 테스트 → `vsce package` → .vsix 산출물. 태그 `vscode-v*`에서 버전 비교 → `ovsx create-namespace bibian`(이미 있으면 통과) → `ovsx publish --pre-release -p $OVSX_TOKEN` → `VSCE_TOKEN`이 있으면 `vsce publish --pre-release -p $VSCE_TOKEN`.
- [ ] Step 4: 커밋, PR CI에서 .vsix 산출물 확인.

### Task 6: 사용 안내서와 버전 0.1.0-beta.2

**Files:** Create `packaging/docs/VSCODE.md`, Modify `packaging/docs/INSTALL.md`("다음 문서"에 링크), `CMakeLists.txt`(beta.2), `README.md`(VS Code 한 줄), `editors/vscode/README.md`(마켓 페이지)

- [ ] Step 1: `VSCODE.md`: 설치(마켓 검색 → 알림 → 설치 터미널 → C 컴파일러), 첫 파일과 ▶ 실행, 오류 밑줄과 문제 패널, 설정 2개, 문제 해결(bbnc를 못 찾음, Linux sudo, Windows UAC, 검사 시간 초과), 제거. 문서의 ```bbn 예제는 기존 doc_test가 검사한다.
- [ ] Step 2: 버전 beta.2, 전체 테스트 3 프리셋 + `bbnc version` 출력 `bbnc 0.1.0-beta.2`.
- [ ] Step 3: 커밋, 수동 실행 전체 CI(workflow_dispatch) 통과 확인.

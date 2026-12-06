# bbnc 자체 설치 구현 계획

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 설치 스크립트(sh/ps1/cmd)를 없앤다. `bbnc self install / self uninstall / doctor --fix`가 세 OS에서 설치, PATH, C 컴파일러 준비를 모두 맡게 한다.

**Architecture:** 플랫폼과 무관한 설치 로직은 `src/driver/install.c`에 둔다. 문자열 변환은 순수 함수로 만들어 단위 테스트한다. 플랫폼 호출은 `src/driver/sys.h` 뒤로 숨기고, 구현은 `sys_posix.c`와 `sys_win.c`에 둔다. 명령줄 해석과 도움말은 기존 `driver.c`의 COMMANDS 표를 확장한다.

**Tech Stack:** C11, CMake 3.21+, ctest, GitHub Actions (ubuntu-24.04, macos-15, windows-latest + MSYS2 UCRT64).

**Spec:** `docs/superpowers/specs/2026-12-06-bbnc-self-install-design.md`

## Global Constraints

- 모든 bbnc 출력은 영어다. 설치 단계도 마찬가지다 (소유자 확인, 2026-12-06 18:14 KST).
- 종료 코드는 0 성공, 1 실패, 2 잘못된 인자다.
- 기본 설치 위치는 Linux/macOS `~/.local/bin/bbnc`, Windows `%LOCALAPPDATA%\Programs\bibian\bin\bbnc.exe`다.
- 설치 기록 파일은 `<prefix>/bin/.bibian-install`이다. uninstall은 이 파일에 적힌 것만 되돌린다.
- 셸 설정 파일 표시: 시작 줄 `# >>> bibian >>>`, 끝 줄 `# <<< bibian <<<`.
- 시스템을 바꾸는 단계(패키지 설치, PATH 수정)는 `-y`가 없으면 한 번 묻는다. 표준 입력이 터미널이 아니고 `-y`도 없으면 묻지 않고 "no"로 처리해 실패시킨다. 멈춰서 기다리면 안 된다.
- `self upgrade`, 여러 버전 공존, 패키지 관리자 배포는 만들지 않는다.
- 커밋은 `dev` 브랜치에만 한다. 모든 작업은 asan 프리셋도 통과해야 한다.

## Review Focus

1. 공백과 한글이 든 경로(`C:\Users\김 철수\...`, `--prefix "/tmp/내 폴더"`): Windows는 앱 매니페스트의 `activeCodePage=UTF-8`로 argv와 A 계열 API를 UTF-8로 맞춘다. 레지스트리와 파일 API는 W 계열과 UTF-8↔UTF-16 변환을 쓴다. Task 1과 Task 6에서 테스트한다.
2. 이미 설치된 bbnc를 다시 설치하는 경우와, 설치된 bbnc 자신이 uninstall하는 경우(Windows는 실행 중인 exe를 지울 수 없다): Task 3에서 다룬다.
3. 셸 설정 파일이 마지막 줄바꿈 없이 끝나거나, CRLF이거나, 이미 bibian 블록이 있는 경우: 블록이 한 번만 존재하고 제거하면 원래 바이트로 돌아와야 한다. Task 1에서 테스트한다.
4. Windows 사용자 PATH가 REG_EXPAND_SZ이고 `%USERPROFILE%` 같은 변수를 담은 경우: 확장하지 않고 원문 그대로 보존한다. 같은 항목이 대소문자나 끝의 `\`만 다르게 이미 있으면 추가하지 않는다. Task 1과 Task 3에서 테스트한다.
5. 터미널이 아닌 표준 입력(CI, 파이프)에서 `-y` 없이 실행: 멈추지 않고 1로 끝나야 한다. Task 2와 Task 4에서 테스트한다.

---

### Task 1: 순수 문자열 변환 (셸 블록, PATH 목록, 설치 기록)

**Files:**
- Create: `src/driver/install_text.h`, `src/driver/install_text.c`
- Test: `tests/unit/install_test.c`, `tests/tests.cmake`(unit/install 등록)

**Interfaces:**
- Produces:
  - `char *rc_block_add(const char *text, const char *block_body)`: 기존 bibian 블록을 지우고 맨 끝에 `\n# >>> bibian >>>\n<body># <<< bibian <<<\n`을 붙인 새 문자열을 돌려준다. 원래 줄바꿈 형식(CRLF/LF)을 따른다.
  - `char *rc_block_remove(const char *text, bool *found)`: 블록과, add가 붙인 앞쪽 빈 줄 하나를 지운다.
  - `char *path_list_add(const char *list, const char *dir, bool *changed)`: `;`로 구분하고, 비교는 대소문자와 끝 `\`를 무시한다.
  - `char *path_list_remove(const char *list, const char *dir, bool *changed)`
  - `InstallRecord`(`bool path_added; bool rc_files[RC_MAX]; char *bbn_cc_set;` 등)와 `char *record_write(const InstallRecord*)`, `bool record_read(const char*, InstallRecord*)`. 형식은 `key=value` 줄이다.
  - 모든 반환 문자열은 `bbn_malloc`으로 할당하고 호출자가 `free`한다.

- [ ] **Step 1: 실패하는 테스트 작성** `install_test.c`
  - `rc_block_add("a\n", body)` → `"a\n\n# >>> bibian >>>\n" body "# <<< bibian <<<\n"`
  - `rc_block_add("a", body)`(줄바꿈 없음) → `"a\n\n# >>> bibian >>>\n..."`
  - CRLF 입력이면 출력 블록도 CRLF이다.
  - 블록이 이미 있으면 add 뒤에도 정확히 한 번만 나온다.
  - `rc_block_remove(rc_block_add(x, b))`는 `x`와 바이트 단위로 같다. x는 `""`, `"a"`, `"a\n"`, `"a\r\n"` 각각이다.
  - `path_list_add("C:\\A;%USERPROFILE%\\bin", "c:\\a\\", &ch)`는 원문 그대로이고 `ch=false`다.
  - `path_list_add("", "C:\\B", &ch)`는 `"C:\\B"`다.
  - `path_list_remove("C:\\A;C:\\B;", "c:\\b", &ch)`는 `"C:\\A"`다.
  - `record_read(record_write(r))`는 r과 같다. 경로에 공백과 한글을 넣어 확인한다.
- [ ] **Step 2: 실행해 실패 확인** `ctest --preset debug -R unit/install`. 예상 결과는 컴파일 실패(헤더 없음)다.
- [ ] **Step 3: 구현** `install_text.c`. 플랫폼 호출은 없다.
- [ ] **Step 4: 통과 확인** `ctest --preset debug -R unit/ && ctest --preset asan -R unit/`
- [ ] **Step 5: 커밋** `install: 셸 블록, PATH 목록, 설치 기록 변환`

### Task 2: 플랫폼 계층과 명령줄

**Files:**
- Create: `src/driver/sys.h`, `src/driver/sys_posix.c`, `src/driver/sys_win.c` (`#ifdef _WIN32`로 한쪽만 컴파일되게 한다), `src/bbnc.manifest`, `src/bbnc.rc`
- Modify: `src/driver/driver.c`(COMMANDS, parse_options, HELP_MAIN), `CMakeLists.txt`(Windows에서 bbnc.rc 추가)
- Test: `tests/errors/self_*.cmdline` + `.err`

**Interfaces:**
- Produces (`sys.h`):
  - `char *sys_self_path(void)`: 실행 중인 bbnc의 절대 경로.
  - `char *sys_home(void)`, `char *sys_default_prefix(void)`
  - `int sys_copy_exe(const char *from, const char *to)`: 임시 이름으로 복사한 뒤 rename한다. 권한은 0755이고, macOS에서는 `com.apple.quarantine`을 지운다.
  - `int sys_remove_self_or_file(const char *path)`: Windows에서 실행 중인 파일이면 `.old`로 rename하고 재부팅 시 삭제를 예약한다.
  - `bool sys_stdin_is_tty(void)`
  - `bool sys_ask(const char *question, bool assume_yes)`: tty가 아니고 assume_yes도 아니면 false. 기본값은 N.
  - `char *sys_user_env_get(const char *name)`, `int sys_user_env_set(const char *name, const char *value)`: Windows는 HKCU\Environment를 쓰고, 기존 값의 타입(REG_SZ/REG_EXPAND_SZ)을 보존하며, 끝나면 `WM_SETTINGCHANGE`를 보낸다. POSIX에서는 쓰지 않으므로 -1을 돌려준다.
  - `bool sys_launched_from_explorer(void)`: Windows에서 `GetConsoleProcessList()==1`. 그 밖은 false.
- Produces (driver): `ACT_SELF_INSTALL`, `ACT_SELF_UNINSTALL`. Options에 `bool yes, no_modify_path, fix; const char *prefix;`를 추가한다. `doctor`는 `--fix`와 `-y`를 받는다.

- [ ] **Step 1: 실패하는 골든 테스트 작성** (`tests/errors/`)
  - `self_no_sub.cmdline` `self` → `error: 'self' needs a command: install or uninstall`, exit 2
  - `self_bad_sub.cmdline` `self upgrade` → `error: unknown 'self' command 'upgrade'; use install or uninstall`, exit 2
  - `self_bad_opt.cmdline` `self install --path` → `error: unknown option '--path'; run 'bbnc help self'`, exit 2
  - `self_prefix_missing.cmdline` `self install --prefix` → `error: '--prefix' needs a folder`, exit 2
  - `doctor_bad_opt.cmdline` `doctor --fx` → `error: unknown option '--fx'; run 'bbnc help doctor'`, exit 2
  - `help_self.cmdline` `help self` → usage `bbnc self install [-y] [--prefix <dir>] [--no-modify-path]` / `bbnc self uninstall [-y] [--prefix <dir>]` 와 설명
- [ ] **Step 2: 실행해 실패 확인** `ctest --preset debug -R errors/self`
- [ ] **Step 3: 구현.** 명령줄 해석은 driver.c, 플랫폼 함수는 sys_*.c에 둔다. 매니페스트에는 `<activeCodePage>UTF-8</activeCodePage>`과 Windows 10 supportedOS를 넣는다. 이 단계의 install과 uninstall 동작은 `error: not implemented`로 둔다. `HELP_MAIN`에 `self install|uninstall    install or remove bbnc for this user` 한 줄을 넣는다.
- [ ] **Step 4: 통과 확인.** `sh tools/dev.sh golden` 후 diff를 확인하고 `ctest --preset debug && ctest --preset asan`을 돌린다.
- [ ] **Step 5: 커밋** `driver: self 명령줄과 플랫폼 계층`

### Task 3: self install / self uninstall

**Files:**
- Create: `src/driver/install.c`, `src/driver/install.h`
- Modify: `src/driver/driver.c`(연결)
- Test: `tests/install.cmake`(CMake 스크립트 테스트), `tests/tests.cmake`(등록)

**Interfaces:**
- Consumes: Task 1의 변환 함수, Task 2의 `sys_*`
- Produces: `int install_run(const InstallOptions *o)`, `int uninstall_run(const InstallOptions *o)`. `InstallOptions { const char *prefix; bool yes, modify_path; }`. 설치 중에 C 컴파일러를 확인하는 부분은 Task 4의 `cc_ensure(bool yes)`를 부른다. 이 작업에서는 그 함수를 "기존 doctor 검사만 하는" 형태로 먼저 두고, Task 4에서 확장한다.
- 순서는 설계 문서의 "설치 순서" 1~6을 따른다. POSIX의 셸 설정 파일 선택 규칙도 설계 문서 표를 따른다. fish는 `~/.config/fish/conf.d/bibian.fish` 파일 하나이고, 블록 대신 파일을 통째로 만들고 지운다.

- [ ] **Step 1: 실패하는 통합 테스트 작성** `tests/install.cmake`. `HOME`(Windows는 `USERPROFILE`, `LOCALAPPDATA`)을 빌드 폴더 안의 임시 폴더로 바꿔 실행하고 다음을 확인한다.
  - `self install -y --prefix <tmp>/내 폴더 --no-modify-path` → exit 0. `<prefix>/bin/bbnc[.exe]`가 있고 `version`이 같다. 출력에 `add this folder to PATH:`가 있다.
  - (POSIX) `--no-modify-path` 없이 실행한 뒤 HOME의 `.profile`(또는 macOS `.zshrc`)에 블록이 정확히 하나 있다. 두 번째 install 뒤에도 하나다.
  - (POSIX) 미리 만들어 둔 `.bashrc`, `.zshrc`, `config/fish`에 각각 반영된다.
  - `self uninstall -y --prefix ...` → exit 0. 실행 파일이 없고, 셸 설정 파일이 설치 전과 바이트 단위로 같다.
  - 설치된 bbnc 자신으로 `self uninstall` → exit 0 (Windows는 `.old`를 남겨도 된다).
  - 표준 입력을 `/dev/null`(Windows `NUL`)로 두고 `-y` 없이 `self install`을 실행하면 PATH 단계에서 묻지 않고 exit 1이다. 출력에 `run with -y to accept`가 있다.
- [ ] **Step 2: 실행해 실패 확인** `ctest --preset debug -R install`
- [ ] **Step 3: 구현** `install.c`
- [ ] **Step 4: 통과 확인** `ctest --preset debug && ctest --preset asan`, `sh tools/bench.sh` 회귀 없음
- [ ] **Step 5: 커밋** `install: self install, self uninstall`

### Task 4: doctor --fix (C 컴파일러 준비)

**Files:**
- Create: `src/driver/cc_fix.c`, `src/driver/cc_fix.h`
- Modify: `src/driver/driver.c`(doctor 출력의 해결 안내를 `bbnc doctor --fix`로 통일)
- Test: `tests/unit/install_test.c`(계획 생성 함수), `tests/errors/doctor_*.cmdline`

**Interfaces:**
- Produces:
  - `CcPlan cc_plan(const SysProbe *probe)`: 순수 함수다. `SysProbe`에는 OS, 패키지 관리자 유무(apt-get/dnf/pacman/zypper/apk), root 여부, sudo 유무, MSYS2 경로, winget 유무가 들어 있다. `CcPlan`은 실행할 argv 목록 또는 "안내만" 메시지다.
  - `int cc_ensure(bool yes)`: 검사, 계획 표시, `sys_ask`, 실행, 재검사를 차례로 한다. Windows에서 gcc를 찾거나 설치하면 사용자 `BBN_CC`를 설정하고, 설치 기록에 남기도록 호출자에게 알린다.
- 명령 표:

  | 환경 | 명령 |
  |---|---|
  | apt-get | `apt-get update` 후 `apt-get install -y gcc libc6-dev` |
  | dnf | `dnf install -y gcc` |
  | pacman | `pacman -S --needed --noconfirm gcc` |
  | zypper | `zypper install -y gcc` |
  | apk | `apk add gcc musl-dev` |

  - root가 아니면 앞에 `sudo`를 붙인다. sudo가 없으면 "안내만"으로 끝낸다.
  - macOS는 `xcode-select --install`을 실행하고, "끝나면 다시 실행하라"는 안내와 함께 exit 1로 끝낸다.
  - Windows는 `winget install --id MSYS2.MSYS2 -e --accept-source-agreements --accept-package-agreements`를 실행한 뒤, `<msys>\usr\bin\bash.exe -lc "pacman -S --needed --noconfirm mingw-w64-ucrt-x86_64-gcc"`(MSYSTEM=UCRT64)를 실행한다.

- [ ] **Step 1: 실패하는 테스트 작성.** `cc_plan`의 각 환경 조합에 대해 기대 argv를 확인한다(apt+root, apt+sudo, apt+no sudo → 안내만, apk, macOS, Windows+winget, Windows without winget → 안내만). 골든 `doctor_fix_notty`도 만든다. 컴파일러가 없는 상황은 `BBN_CC=bbn-no-such-cc`로 흉내 낸다. 기대는 `bbnc doctor --fix`를 표준 입력 없이 실행하면 계획을 출력하고 exit 1이다.
- [ ] **Step 2: 실패 확인**
- [ ] **Step 3: 구현.** `self install`이 `cc_ensure`를 부르게 한다.
- [ ] **Step 4: 통과 확인** debug와 asan
- [ ] **Step 5: 커밋** `doctor --fix: C 컴파일러 설치 제안`

### Task 5: Windows 더블클릭 설치

**Files:**
- Modify: `src/driver/driver.c`

**Interfaces:**
- Consumes: `sys_launched_from_explorer`, `install_run`
- 동작: 인자가 없고 탐색기에서 실행되었으면 `Install bibian <version> for this user? [Y/n]`를 묻는다. 기본값은 Y다. 예이면 `install_run({prefix=default, yes=true, modify_path=true})`를 부르고, 아니면 도움말을 출력한다. 끝에는 `Press Enter to close.`를 출력하고 줄 하나를 읽은 뒤 종료한다.

- [ ] **Step 1: 테스트.** 탐색기 실행은 자동 테스트가 어렵다. 판정 함수를 `bool should_offer_install(int argc, bool from_explorer)`로 분리해 단위 테스트한다.
- [ ] **Step 2: 실패 확인 → Step 3: 구현 → Step 4: 통과 확인**
- [ ] **Step 5: 수동 확인 항목을 PR/커밋 본문에 적는다.** 소유자가 Windows에서 더블클릭으로 설치, 새 터미널에서 `bbnc version`, `bbnc self uninstall`을 확인한다.
- [ ] **Step 6: 커밋** `Windows: bbnc.exe 더블클릭으로 설치`

### Task 6: 배포, 도구, CI 전환

**Files:**
- Delete: `packaging/install.sh`, `packaging/install.ps1`, `packaging/install.cmd`
- Modify: `tools/dev.sh`, `tools/dev.ps1`(`install`/`uninstall`은 빌드한 bbnc의 `self install`/`self uninstall` 호출, `package`는 스크립트 복사 제거), `.github/workflows/ci.yml`, `.github/workflows/release.yml`(배포 폴더에서 스크립트 제거, 검증은 `bin/<plat>/bbnc self install -y --prefix ...`), `CMakeLists.txt`(`BIBIAN_PRERELEASE "alpha.3"`), `docs/BRANCHES.md`(배포 폴더 목록)

- [ ] **Step 1: CI 변경.** 세 OS에서 배포 폴더 밖의 다른 현재 폴더에서 `self install -y`를 PATH 수정 포함으로 실행한다. 그다음 새 셸에서 `bbnc run examples/rename.bbn`을 돌린다(Windows는 레지스트리에서 PATH를 다시 읽음). 마지막으로 `self uninstall -y` 후 `bbnc`가 PATH에 없는지 확인한다. Windows는 `D:\a\내 폴더`처럼 한글과 공백이 든 prefix로 한 번 더 돌린다.
- [ ] **Step 2: 로컬 확인** `sh tools/dev.sh package && sh tools/dev.sh install && bbnc doctor && sh tools/dev.sh uninstall`
- [ ] **Step 3: 커밋하고 push.** CI가 세 OS 모두 녹색이어야 한다. follow 워크플로가 release에 `bibian 0.0.1-alpha.3`을 올리는지 확인한다.

### Task 7: 안내 문서

**Files:**
- Modify: `packaging/README.md`(사용자 전용), `README.md`(개발자 전용)
- Create: `docs/reference/cli.md`
- Test: `tests/docs.cmake`(등록은 tests.cmake). `bbnc help`의 COMMANDS 이름과 `help <cmd>`의 usage 줄이 모두 cli.md에 그대로 나오는지 검사한다.

- [ ] **Step 1: 실패하는 문서 검사 작성** → 실패 확인 (cli.md 없음)
- [ ] **Step 2: `docs/reference/cli.md` 작성.** 명령마다 usage, 설명, 옵션, 예를 적고, 환경 변수(BBN_CC, BBN_CFLAGS, MSYS2_ROOT)와 종료 코드도 담는다.
- [ ] **Step 3: `packaging/README.md` 재작성.** 순서는 다음과 같다.
  - 설치:
    - Windows: "bin\windows-x64\bbnc.exe 더블클릭"
    - Linux: `./bin/linux-x64/bbnc self install`
    - macOS: `xattr -d com.apple.quarantine` 한 줄 + `self install`
  - 새 터미널에서 `bbnc doctor`
  - 첫 프로그램
  - 자주 쓰는 명령 5개
  - 문제 해결: PATH가 안 잡힐 때, 컴파일러 오류 시 `doctor --fix`, 제거
  - 개발 용어는 넣지 않는다. 문서는 한국어다(사용자 문서이며 bbnc 출력과는 별개).
- [ ] **Step 4: 루트 `README.md` 정리.** 사용자 설치 표를 빼고 packaging/README.md와 cli.md로 연결한다. 개발 환경, 빌드, 테스트 내용만 남긴다.
- [ ] **Step 5: 통과 확인** `ctest --preset debug -R docs`
- [ ] **Step 6: 커밋, push, CI 녹색 확인** `docs: 사용자 안내와 CLI 참조 분리`

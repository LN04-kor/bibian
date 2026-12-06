# bibian 설치·실행 환경 구현 계획

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 처음 받는 사람이 OS별 설치기 하나로 bbnc와 C 컴파일러를 갖추고, 어느 경로에서든 `bbnc run x.bbn`을, Windows에서는 `.bbn` 더블클릭으로 실행할 수 있게 한다.

**Architecture:** 설치·점검 로직은 모두 bbnc 안의 C 코드(`setup`, `uninstall`, `doctor`)에 둔다. Windows는 Inno Setup `setup.exe`가 파일 복사, 파일 연결, 시작 메뉴, 제거 항목을 맡고 끝에 `bbnc setup --installer -y`를 부른다. Linux·macOS는 `install.sh`, Windows CLI는 `install.ps1`이 bbnc를 받아 `bbnc setup`을 부른다. 산출물은 소유자가 태그를 push하면 워크플로가 GitHub Release에 올린다.

**Tech Stack:** C11, CMake 3.21+, ctest 골든 테스트, GitHub Actions, Inno Setup 6, POSIX sh, PowerShell 5.1.

**Spec:** `docs/superpowers/specs/2026-12-06-cli-install-design.md` (이하 "설계"). 각 태스크는 설계의 절 번호를 인용한다.

**재사용 원본:** 이전 저장소 스냅샷 `LN04-kor/ProgrammingLanguageDevs` 저장소의 `bibian-old/src/driver/{sys.h,sys_posix.c,sys_win.c,install_text.[ch],install.[ch],cc_fix.[ch]}`, `bibian-old/tests/unit/install_test.c`, `bibian-old/tests/install.cmake`. 가져올 때 아래 태스크가 정한 차이만 바꾼다.

## Global Constraints

- 출력 문구는 영어(ASCII). 진단 형식 `file:line:col: error[CODE]: message`는 그대로.
- 종료 코드: 0 성공, 1 실패(점검 실패 포함), 2 잘못된 명령줄, 3 메모리 부족.
- 기본 위치: Linux/macOS `~/.local/bin/bbnc`, Windows `%LOCALAPPDATA%\Programs\bibian\bin\bbnc.exe`.
- 설치 기록 파일: `<prefix>/bin/.bibian-install`.
- Windows에서 `BBN_CC`를 사용자 환경 변수로 저장하지 않는다 (설계 12-2).
- 컴파일러 찾는 순서: `BBN_CC` → (Windows) `<MSYS2_ROOT 또는 C:\msys64>\ucrt64\bin\gcc.exe` → `cc`, `gcc`, `clang`.
- 예약 명령: `new`, `add`, `remove`, `update`, `fetch`, `test`, `fmt` → `error: 'X' is not available yet`, 종료 코드 2.
- 태그는 소유자만 단다. `v` 없음, 예: `0.0.1-alpha.4`. 자동화는 태그를 만들지 않는다.
- macOS/Windows CI는 커밋 메시지 `[full-ci]` 또는 태그 배포 때만.
- 모든 태스크 끝에 `sh tools/dev.sh test debug`와 `sh tools/dev.sh test asan`, 마지막 태스크 전 `release` 프리셋까지 통과.

## Review Focus

1. **공백·한글이 든 경로** (`C:\Users\김 철수\`, `~/내 폴더/hello.bbn`): setup, run, `run --pause`의 폴더 이동이 모두 동작해야 한다. → Task 4, Task 5 테스트에 공백+한글 경로 케이스.
2. **비대화 실행** (`curl | sh`, CI, tty 없음): 묻는 단계에서 멈추지 않고 `-y` 안내와 종료 코드 1로 끝나야 한다. → Task 4 `setup_no_tty` 테스트, Task 7 install.sh의 `/dev/tty` 처리.
3. **이미 설치된 상태에서 다시 설치** (업데이트, 스크립트와 setup.exe 혼용): PATH 블록이 중복되지 않고 기록 하나만 남아야 한다. → Task 4 `setup_twice` 테스트.
4. **사용자가 직접 넣은 PATH·셸 설정**: uninstall이 표시 블록 밖을 건드리지 않아야 한다. → Task 1 `test_rc_roundtrip`(기존) 유지, Task 4 `uninstall_keeps_user_lines`.
5. **컴파일러가 있지만 동작하지 않음** (macOS xcrun 껍데기, 헤더 없는 gcc, 쓰기 금지 폴더): "bbnc bug"가 아니라 분류된 이유가 나와야 한다. → Task 2 분류 단위 테스트, Task 3 가짜 `BBN_CC` 골든.

---

### Task 1: 플랫폼 계층과 설치 텍스트 복원

**Files:**
- Create (원본에서 복사): `src/driver/sys.h`, `src/driver/sys_posix.c`, `src/driver/sys_win.c`, `src/driver/install_text.h`, `src/driver/install_text.c`, `tests/unit/install_test.c`
- Modify: `tests/tests.cmake` (unit/install 등록), `src/driver/driver.c` (콘솔 초기화를 `sys_console_init()`로 되돌림)

**Interfaces:**
- Produces: 원본 `sys.h` 전체(단 `sys_launched_from_explorer` 삭제), `install_text.h`의 `rc_block_add/remove`, `rc_legacy_remove`, `path_list_add/remove`, `record_write/read/free`.
- `InstallRecord`에 필드 추가: `char *installer; /* NULL 또는 "inno" */`. 기록 파일 줄 형식 `installer=inno`.
- `should_offer_install` 삭제(더블클릭 설치 없음).

- [ ] **Step 1:** 원본 파일을 복사하고 `tests/tests.cmake`에 `install_test`를 다시 등록. `test_offer_install` 삭제.
- [ ] **Step 2: 실패하는 테스트 추가** — `test_record_installer`: `installer=inno`가 든 기록을 `record_read` → `r.installer`가 `"inno"`, `record_write` 결과에 `installer=inno\n` 포함. 필드 없는 기록은 `r.installer == NULL`.
- [ ] **Step 3:** `ctest --preset debug -R unit/install` → FAIL.
- [ ] **Step 4:** `InstallRecord.installer` 읽기·쓰기 구현.
- [ ] **Step 5:** debug, asan 전체 통과 확인 후 커밋 `driver: restore sys layer and install text helpers`.

### Task 2: 컴파일러 찾기와 실패 분류

**Files:**
- Create: `src/driver/cc.h`, `src/driver/cc.c`
- Modify: `src/driver/proc.h`, `src/driver/proc.c`, `src/driver/driver.c` (`build_and_run`)
- Test: `tests/unit/cc_test.c` (tests.cmake 등록)

**Interfaces:**
- Produces:
  - `int proc_run_capture(char *const argv[], const char *stderr_path, int *os_error);` 표준 오류를 `stderr_path` 파일로 받는다(NULL이면 물려줌). 시작 실패면 -1이고 `*os_error`에 errno 또는 GetLastError. 기존 `proc_run`은 이것을 `NULL`로 부르는 얇은 함수로.
  - `char *cc_find(void);` 설계 7.1 순서로 찾은 컴파일러(전체 경로 또는 이름, bbn_malloc). 없으면 NULL. Windows MSYS2 gcc면 `proc_use_tool_dir` 호출.
  - `typedef enum { CC_FAIL_MISSING, CC_FAIL_WRITE, CC_FAIL_XCODE, CC_FAIL_BLOCKED, CC_FAIL_BUG } CcFail;`
  - `CcFail cc_classify(int start_rc, int os_error, const char *stderr_text, bool ran_output, int run_os_error);` 순수 함수.
  - `void cc_explain(CcFail f, const char *cc, FILE *out);` 설계 7.2의 메시지.

- [ ] **Step 1: 실패하는 테스트** `tests/unit/cc_test.c`:
  - 시작 실패(-1) → `CC_FAIL_MISSING`
  - stderr에 `"cannot open output file"` 또는 `"Permission denied"` → `CC_FAIL_WRITE`
  - stderr에 `"xcrun: error"` 또는 `"xcode-select"` → `CC_FAIL_XCODE`
  - 컴파일 성공 후 실행 시작 실패, `run_os_error` ∈ {4551, 225, 1260, 5} → `CC_FAIL_BLOCKED`
  - 그 밖의 비영 종료 + 일반 stderr → `CC_FAIL_BUG`
- [ ] **Step 2:** `ctest --preset debug -R unit/cc` → FAIL.
- [ ] **Step 3:** `proc_run_capture`, `cc_find`, `cc_classify`, `cc_explain` 구현. `build_and_run`은 컴파일러 stderr를 임시 폴더의 `cc.err`로 받아 그대로 한 번 출력한 뒤, 실패면 `cc_explain` 출력. `"this is a bbnc bug"`는 `CC_FAIL_BUG`일 때만, `run 'bbnc doctor' and include its output` 안내와 함께.
- [ ] **Step 4: 골든** `tests/errors/cc_missing.cmdline`: 환경 변수를 넣을 수 없으므로 `tests/golden.cmake`에 `NAME.env` 지원 추가(한 줄 `KEY=VALUE`, `cmake -E env`로 전달). `cc_missing.env` = `BBN_CC=bbn-no-such-cc`, cmdline `run hello.bbn` → 기대 출력에 `C compiler 'bbn-no-such-cc' was not found`와 `bbnc doctor --fix`.
- [ ] **Step 5:** debug, asan 통과 후 커밋 `driver: find the C compiler and explain its failures`.

### Task 3: 설치 계획과 `doctor`

**Files:**
- Create (원본에서 가져와 수정): `src/driver/cc_fix.h`, `src/driver/cc_fix.c`
- Create: `src/driver/doctor.h`, `src/driver/doctor.c`
- Modify: `src/driver/driver.c` (명령 `doctor` 추가, help 갱신)
- Test: `tests/unit/install_test.c` (`test_cc_plan`), `tests/errors/doctor_*.cmdline`

**Interfaces:**
- Consumes: Task 2 `cc_find`, `cc_classify`, `proc_run_capture`.
- Produces:
  - `CcProbe`(원본) + `bool doas;` 추가. `CcPlan` 원본 그대로.
  - `CcPlan cc_plan(const CcProbe *probe);` 아래 명령을 만든다.
  - `int cc_fix_run(bool yes);` 원본과 같되 `persist`/`BBN_CC` 저장 제거.
  - `int doctor_run(bool fix, bool yes);` 종료 코드 0(모두 정상) / 1(빠진 것 있음).
  - `int doctor_smoke(char **detail);` hello 컴파일·실행. 0 성공.

- [ ] **Step 1: 실패하는 테스트** `test_cc_plan` 기대값을 설계 7.1·12-18~20으로 바꾼다:
  - apt: 단계1 `apt-get update`, 단계2 `apt-get install -y --no-install-recommends gcc libc6-dev` (root 아니고 sudo 있으면 각 단계 앞에 `sudo`)
  - dnf `dnf install -y gcc glibc-devel`, pacman `pacman -S --needed --noconfirm gcc`, zypper `zypper install -y gcc`, apk `apk add gcc musl-dev`
  - root 아님 + sudo 없음 + doas 있음 → `doas` 접두; 둘 다 없음 → `nsteps == 0`, `manual`에 `"run as root:"`
  - 패키지 관리자 없음 → `manual`에 `"install gcc and the C library headers"`
  - macOS → `xcode-select --install`, `rerun_after == true`
  - Windows, winget 있음, MSYS2 없음 → 단계1 `winget install --id MSYS2.MSYS2 -e --accept-source-agreements --accept-package-agreements`, 단계2 `<msys_bash> -lc "pacman -S --needed --noconfirm mingw-w64-ucrt-x86_64-gcc"`
  - Windows, winget 없음 → `manual`에 `https://www.msys2.org`
- [ ] **Step 2:** FAIL 확인 → `cc_plan` 수정 → PASS.
- [ ] **Step 3: `doctor` 출력 형식 고정 (골든).** 형식:
  ```
  bbnc <version>
  location: <path to bbnc>
  on PATH: yes|no
  C compiler: <path or name> (<first line of --version>)|not found
  test program: ok|failed: <reason>
  ```
  끝 줄: 모두 정상이면 `everything works.`, 아니면 `run 'bbnc doctor --fix' to install what is missing.`. 골든 `doctor_missing_cc`(env `BBN_CC=bbn-no-such-cc`, 종료 코드 1). 경로·버전이 환경마다 달라 비교가 어려운 줄은 golden.cmake에서 `NAME.filter`(정규식 → 대체 문자열 한 줄씩)로 가린다.
- [ ] **Step 4:** `doctor --fix`: 컴파일러 없으면 `cc_fix_run(yes)` → 다시 점검. 표준 입력이 tty가 아니고 `-y` 없으면 묻지 않고 계획만 출력, 종료 코드 1. 골든 `doctor_fix_no_tty`.
- [ ] **Step 5:** MSYS2 설치 단계 전에 `"this may show a Windows permission (UAC) prompt"` 출력.
- [ ] **Step 6:** 통과 후 커밋 `driver: bbnc doctor and compiler install plans`.

### Task 4: `setup`과 `uninstall`

**Files:**
- Create (원본 install.c에서 수정): `src/driver/install.h`, `src/driver/install.c`
- Modify: `src/driver/driver.c` (명령 `setup`, `uninstall`)
- Test: `tests/install.cmake` (원본 기반), `tests/errors/setup_*.cmdline`

**Interfaces:**
- Consumes: Task 1 sys/install_text, Task 3 `cc_fix_run`, `doctor_smoke`.
- Produces:
  - `typedef struct { const char *prefix; bool yes; bool modify_path; bool installer; } InstallOptions;`
  - `int setup_run(const InstallOptions *o);` `int uninstall_run(const InstallOptions *o);`
- 원본과 다른 점:
  - `--installer`: 복사 건너뜀, 기록에 `installer=inno`, smoke 결과로 종료 코드.
  - `uninstall`: 기록에 `installer=inno`가 있고 `--installer`가 없으면 `<prefix>\unins000.exe`를 띄우고 종료 0 (Inno가 `{app}`=prefix, exe는 `{app}\bin`).
  - Windows에서 `BBN_CC` 저장 없음.
  - macOS 셸 설정 파일 처리 = Linux와 같음(없으면 `~/.zshrc`). `-y` 없으면 수정 전에 한 번 묻는다.
  - smoke 실패: 설치는 남기고 `cc_explain` 출력, 종료 코드 1.
  - 끝 안내: POSIX `"open a new terminal (or log in again), then run: bbnc help"`, Windows `"OPEN A NEW TERMINAL before using bbnc"`.
  - MSYS2는 uninstall에서 지우지 않고 `"MSYS2 was left in place; remove it from Settings > Apps if you no longer need it"` 출력.
- [ ] **Step 1: 실패하는 테스트** `tests/install.cmake`(임시 HOME, `--prefix "<tmp>/내 폴더"`):
  - `setup -y --prefix P` → `P/bin/bbnc` 존재, 기록 존재, 셸 설정 파일에 블록 1개
  - `setup_twice`: 두 번 실행 → 블록 여전히 1개
  - `uninstall_keeps_user_lines`: 셸 설정 파일에 사용자 줄을 넣고 setup → uninstall → 사용자 줄 그대로, 블록 0개, `P/bin/bbnc` 없음
  - `setup_no_tty`: 표준 입력 파일, `-y` 없음 → 종료 코드 1, 출력에 `run again with -y`
- [ ] **Step 2:** FAIL 확인 → 구현 → PASS.
- [ ] **Step 3: 명령줄 오류 골든** (원본의 self_* 테스트를 `setup`/`uninstall` 이름으로): 알 수 없는 옵션, `--prefix` 값 없음, `uninstall --no-modify-path`(거부).
- [ ] **Step 4:** help에 `setup`, `uninstall`, `doctor` 한 줄씩. 커밋 `driver: bbnc setup and uninstall`.

### Task 5: `run --pause`, 이름 도움, 예약 명령

**Files:**
- Modify: `src/driver/driver.c`
- Test: `tests/run/pause.*`, `tests/errors/run_missing_ext.cmdline`, `tests/errors/reserved_new.cmdline`

- [ ] **Step 1: 실패하는 테스트**
  - `pause`: cmdline `run --pause hello.bbn`, `.in` = 빈 줄 → 출력 끝에 `Press Enter to close.`, 종료 코드 0. 컴파일 오류 파일로도 한 건(`pause_error`): 진단 뒤 같은 문구, 종료 코드 1.
  - `run_missing_ext`: `run hello`(같은 폴더에 hello.bbn 있음) → `error: cannot read 'hello'; did you mean 'hello.bbn'?`, 종료 코드 2.
  - `reserved_new`: `new` → `error: 'new' is not available yet`, 종료 코드 2.
- [ ] **Step 2:** FAIL → 구현. `--pause`는 `run` 바로 뒤에만 허용하고 help에는 넣지 않는다. 실행 전 .bbn 파일의 폴더로 `chdir`(Windows `_chdir`, UTF-8 경로는 manifest 덕분에 그대로). → PASS.
- [ ] **Step 3:** 공백·한글 폴더(`tests/run/한글 폴더/pause_path.bbn`)를 상위 폴더에서 `run --pause "한글 폴더/pause_path.bbn"`로 실행하는 골든. 프로그램이 상대 경로 `input.txt`를 읽어 출력.
- [ ] **Step 4:** 커밋 `driver: run --pause for file association, did-you-mean .bbn, reserved commands`.

### Task 6: Windows 콘솔 UTF-8

**Files:**
- Modify: `src/emit_c/emit_c.c` (main 머리), `runtime/bbn_rt.c`, `src/driver/sys_win.c`, `src/driver/driver.c`
- Test: `tests/lower` 또는 emit-c 골든 중 main을 보여 주는 것 갱신

**Interfaces:**
- Produces: 런타임 `void bbn_rt_console_init(void);` (Windows: 입력·출력 코드페이지 저장 → UTF-8로, `atexit`와 `SetConsoleCtrlHandler`로 복구. 다른 OS 빈 함수). 생성된 `main`의 첫 줄에서 호출.
- `sys_console_init()`도 같은 저장·복구를 한다.

- [ ] **Step 1:** emit-c 골든 갱신(`bbn_rt_console_init();`가 main 첫 줄) → 실패 확인 → 구현 → 통과.
- [ ] **Step 2:** run 테스트가 `-Wall -Wextra -Werror`로 컴파일되므로 Linux에서 새 함수가 경고 없이 빠지는지 확인.
- [ ] **Step 3:** `[full-ci]` 커밋으로 Windows CI에서 `utf8` run 테스트 통과 확인. 커밋 `runtime: UTF-8 console on Windows, restored on exit [full-ci]`.

### Task 7: 배포용 빌드와 개발 setup 정리

**Files:**
- Modify: `tools/dev.sh`, `tools/dev.ps1` (Node 검사·설치 제거, 설계 9), `CMakePresets.json` (preset `dist`: Release, Linux에서 `-static`), `.github/workflows/ci.yml`
- Create: `tools/dist.sh` (한 OS용 산출물 하나 만들기)

**Interfaces:**
- Produces: `sh tools/dist.sh <out-dir>` → `<out-dir>/bbnc-<os>-<cpu>[.exe]` 하나. os∈{linux, macos, windows}, cpu∈{x64, arm64, universal}.
  - Linux: Alpine 컨테이너 안에서 실행하는 것을 전제로 `-static`, strip.
  - macOS: `CMAKE_OSX_ARCHITECTURES="arm64;x86_64"`, `MACOSX_DEPLOYMENT_TARGET=11.0`, strip 후 `codesign -s - -f` → `bbnc-macos-universal`.
  - Windows(UCRT64): `-static`, strip → `bbnc-windows-x64.exe`.
- [ ] **Step 1:** dev setup에서 Node 제거, CI의 `setup --with-clang` 호출이 계속 통과하는지 확인.
- [ ] **Step 2:** `tools/dist.sh` 작성. 로컬 Linux에서 `docker run --rm -v "$PWD":/w -w /w alpine:3.20 sh -c 'apk add build-base cmake ninja && sh tools/dist.sh out'` → `out/bbnc-linux-x64` 생성, `file`로 `statically linked` 확인, `ubuntu:20.04` 컨테이너에서 `out/bbnc-linux-x64 version` 실행 성공.
- [ ] **Step 3:** ci.yml Linux 작업에 위 정적 빌드 + `ubuntu:20.04`, `alpine` 컨테이너 실행 확인 단계 추가.
- [ ] **Step 4:** 커밋 `build: static release binaries and leaner dev setup`.

### Task 8: 설치 스크립트, Windows 설치기, 사용자 README

**Files:**
- Create: `packaging/install.sh`, `packaging/install.ps1`, `packaging/README.md`, `packaging/windows/bibian.iss`, `packaging/windows/bibian-terminal.ps1`
- Test: `tests/packaging/install_sh_test.sh` (ctest 등록, POSIX에서만)

**Interfaces:**
- Consumes: Release 자산 이름(Task 7), `release` 브랜치의 `LATEST`(Task 9), `bbnc setup`(Task 4).
- install.sh:
  - 환경 변수 `BIBIAN_PREFIX`(기본 `~/.local`), `BIBIAN_VERSION`(기본: `https://raw.githubusercontent.com/LN04-kor/bibian/release/LATEST`), `BIBIAN_BASE_URL`(기본 `https://github.com/LN04-kor/bibian/releases/download`; 테스트용).
  - OS·CPU 판별: Linux x86_64/aarch64, Darwin → universal. 그 밖에는 지원 목록을 출력하고 종료 1.
  - 받기: curl, 없으면 wget. `SHA256SUMS`로 확인(`sha256sum` 또는 `shasum -a 256`). 불일치면 종료 1.
  - `BIBIAN_PREFIX/bin/bbnc`에 두고 `/dev/tty`를 읽을 수 있으면 `bbnc setup --prefix "$BIBIAN_PREFIX" </dev/tty`, 없으면 `bbnc setup -y`가 아니라 "rerun with: curl ... | sh -s -- -y" 안내(인자 `-y`를 받으면 `setup -y`).
- install.ps1: 같은 규칙, `-Prefix`, `-Yes`. 대상은 `bbnc-windows-x64.exe`. 기본 prefix `%LOCALAPPDATA%\Programs\bibian`. ARM64 Windows도 x64를 받는다.
- bibian.iss: `PrivilegesRequired=lowest`, `DefaultDirName={localappdata}\Programs\bibian`, 파일 `{app}\bin\bbnc.exe`, `ChangesAssociations=yes`, HKCU `Software\Classes\.bbn` → `bibian.file`, 명령 `"{app}\bin\bbnc.exe" run --pause "%1"`, 시작 메뉴 "bibian terminal"(`powershell -NoExit -ExecutionPolicy Bypass -File "{app}\bibian-terminal.ps1"`: `{app}\bin`을 이 창 PATH 앞에 붙이고 `bbnc doctor` 실행), 작업 화면 체크박스 "Install a C compiler if missing"(기본 켬), `[Run]` 끝에 `bbnc.exe setup --installer` + 체크 시 `-y`, `[UninstallRun]` `bbnc.exe uninstall --installer -y`. 버전은 `/DAppVersion=` 인자로.
- packaging/README.md (release 브랜치 README): 설치 3단계(OS별), 첫 프로그램, 자주 쓰는 명령(`run`, `build`, `check`, `doctor`), 문제 해결(SmartScreen "추가 정보 → 실행", macOS "그래도 열기", PATH가 안 잡힐 때, Smart App Control 켜진 PC는 지원 안 함, Windows ARM은 x64 에뮬레이션), 제거. 실제로 되는 것만 적는다(R1).
- [ ] **Step 1: 실패하는 테스트** `install_sh_test.sh`: 로컬 폴더를 `BIBIAN_BASE_URL=file://…`로, 가짜 `LATEST`·`SHA256SUMS`·빌드된 bbnc로 설치 → `$PREFIX/bin/bbnc version` 성공. 해시를 틀리게 하면 종료 1, `checksum` 문구.
- [ ] **Step 2:** install.sh 작성 → PASS. `shellcheck` 통과(CI Linux에 설치).
- [ ] **Step 3:** install.ps1, bibian.iss, bibian-terminal.ps1, README 작성. Windows 작업(`[full-ci]`)에서 `iscc /DAppVersion=0.0.0-test packaging\windows\bibian.iss` 컴파일, `/VERYSILENT /SUPPRESSMSGBOXES /CURRENTUSER`로 설치 → `{app}\bin\bbnc.exe doctor` → 제거 확인.
- [ ] **Step 4:** 커밋 `packaging: install scripts, Windows installer, user README [full-ci]`.

### Task 9: 태그 배포 워크플로

**Files:**
- Create: `.github/workflows/publish.yml`
- Modify: `docs/BRANCHES.md`, `README.md`(개발자용, 배포 절차 링크)

**Interfaces:**
- 트리거: `push: tags: ['[0-9]*']`. 태그와 `CMakeLists.txt`의 전체 버전이 다르면 실패.
- 작업: Linux x64(`ubuntu-latest` + Alpine 컨테이너), Linux arm64(`ubuntu-24.04-arm` + Alpine), macOS(`macos-latest`), Windows(`windows-latest`, MSYS2 UCRT64) 각각 테스트 후 `tools/dist.sh` → Windows는 이어서 `iscc`(없으면 `choco install innosetup -y`)로 `bibian-setup-<버전>.exe`.
- 모은 뒤: `SHA256SUMS` 생성, `gh release create <tag> --prerelease`(버전에 `-`가 있을 때) 자산 6개 + `SHA256SUMS` 업로드. 그다음 `release` 브랜치를 체크아웃해 `README.md`, `install.sh`, `install.ps1`(packaging/에서), `LATEST`(태그 한 줄)로 바꾸고 커밋 `bibian <버전>` push. `release`에 다른 파일은 두지 않는다.
- 권한: `contents: write`만.
- [ ] **Step 1:** 워크플로 작성. `act`가 없으므로 검증은 `actionlint`(CI Linux)로.
- [ ] **Step 2:** BRANCHES.md "출시" 절을 이 절차로 갱신(소유자: 버전 올림 → dev push → 태그 push).
- [ ] **Step 3:** 커밋 `ci: publish binaries and installer on owner's tag`.
- [ ] **Step 4 (소유자):** 버전을 `0.0.1-alpha.4`로 올리고 태그 push → Release와 `release` 브랜치 확인 → 실기 확인 3건(설계 11절: SAC 상태, 한국어 Windows 더블클릭 한글, CLT 없는 macOS).

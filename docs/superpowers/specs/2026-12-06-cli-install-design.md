# bibian 설치·실행 환경 (CLI 환경) 설계

상태: 승인됨 (2026-12-06 21:04 KST). "[결정]"은 소유자가 정한 것, "[Claude 판단]"은 소유자가 정하지 않아 Claude가 정한 것이다.

## 1. 왜

언어 코어(컴파일러, 런타임)는 동작하지만, 처음 받는 사람이 `.bbn`을 실행하기까지 가는 길이 없다. 이전 저장소의 self install 작업은 설치 경로가 셋(스크립트, 더블클릭, CLI)으로 갈라지며 복잡해졌고, 새 저장소로 옮기며 코어만 남기고 지웠다. 이번에는 사용자 쪽 경험을 처음부터 정한다.

세 OS 사용자 역할극(`/mnt/project-files/bibian/install-ux/persona-friction-log.md`, 요구사항 R1~R13)에서 드러난 사실:

- 지금 기본 브랜치 README가 지운 기능을 안내하고, Releases는 0개다. 누구도 첫 단계를 넘지 못한다 (R1).
- Linux 바이너리가 GLIBC 2.34를 요구해 Ubuntu 20.04와 Alpine에서 실행되지 않는다 (R3).
- 개발자 setup이 937 MB를 설치하지만 사용자에게 필요한 것은 C 컴파일러 184 MB뿐이다 (R2).
- C 컴파일러가 어떤 이유로 실패해도 bbnc는 "this is a bbnc bug"라고 말한다 (R4).

## 2. 목표 [결정]

- 처음 받는 사람이 설명서만 따라 바로 세팅할 수 있다. 극단적 기준은 "어린이도"다. GUI는 끝까지 자동, CLI 사용자는 코딩을 안다고 본다.
- GitHub에서 작은 설치기를 받으면 설치기가 나머지를 내려받는다.
- C 컴파일러는 시스템 것(gcc, clang)을 쓴다. 없으면 무엇을 받아야 하는지 알려 주고, 원하면 직접 설치한다.
- 설치가 끝나면 어느 경로에서든 `bbnc run x.bbn`이 된다 (PATH 자동 설정).
- GUI에서는 `.bbn`을 bibian으로 열면 콘솔 창에서 실행되고 출력이 텍스트로 나온다 (파이썬처럼).
- 관리: 실행에 필요한 것이 갖춰졌는지 점검하고, 빠진 것을 알려 주거나 설치한다.

## 3. 하지 않는 것

- bbnc 안으로 들어가고 나오는 셸 (WSL 같은 환경) [결정: 제외].
- `bbnc list` (PC의 .bbn 목록). OS 검색으로 대체한다 [결정: 제외].
- 그래픽 출력, IDE [결정: 보류].
- 자동 업데이트. 업데이트는 "설치기를 다시 실행"이다 [Claude 판단, 소유자 확인 대기].
- 패키지 관리자 배포(winget, Homebrew, apt). alpha 단계에선 등록이 어렵다. 공개 배포 이후 [Claude 판단].
- 컴파일러 동봉. 단, Windows Smart App Control(SAC) 실기 확인 결과에 따라 Windows만 다시 검토한다 (8절).
- 여러 버전 공존.
- 여러 파일 프로젝트, 패키지 관리자. 아래 "로드맵"의 별도 프로젝트다.

## 3.1 로드맵 [결정 2026-12-06 21:00 KST]

목표는 간단한 프로그램부터 대형 작업물까지 표준적인 언어 수준으로 쓰는 것이다. 이는 서로 독립된 세 프로젝트이며 이 순서로 한다.

1. 설치·실행 환경 (이 문서). 단일 파일 `bbnc run|build|check x.bbn`을 완성도 있게.
2. 모듈과 프로젝트 구조 (언어 v0.2): 여러 파일 `use`, 폴더 구조, `bbnc new`.
3. 패키지 관리자: 의존성 선언, 버전, 내려받기, 잠금 파일. 방식(중앙 저장소 vs Git 주소+해시)은 그때 정한다. Claude는 bibian의 "숨은 비용 없음"에 맞는 Git 주소+해시(Go, Zig 방식)를 추천했다.

이 문서는 2, 3을 위해 명령 이름 `new`, `add`, `remove`, `update`, `fetch`, `test`, `fmt`를 예약한다. 지금 이 이름을 입력하면 "not available yet" 오류(종료 코드 2)를 낸다 [Claude 판단].

## 4. 대안과 선택

| 안 | 내용 | 결과 |
|---|---|---|
| A | bbnc가 설치기를 겸함. OS별 한 줄 명령(`curl … \| sh`, `irm … \| iex`)이 bbnc를 받아 `bbnc setup` 실행 | Linux, macOS에 채택 |
| B | OS별 정식 설치기 (Windows setup.exe, macOS .pkg, Linux 스크립트) | Windows만 채택 |
| C | 패키지 관리자로만 배포 | 나중 단계 |

**선택: 섞는 방식** [결정 2026-12-06 20:54 KST]. Windows는 `setup.exe`(Inno Setup), Linux와 macOS는 `install.sh` 한 줄 명령, Windows CLI 사용자용으로 `install.ps1`. 컴파일러 점검·설치와 PATH 설정 로직은 모든 OS에서 bbnc 안의 같은 C 코드가 맡는다. 이유: "어린이 기준"이 실제로 걸리는 곳은 Windows이고, Windows에서 손으로 짜기 가장 어려웠던 부분(파일 연결, 시작 메뉴, "앱 제거" 등록, 다운로드 진행률)을 설치기 도구가 기본으로 제공한다. OS별 실행 파일은 어느 안이든 필요하며 CI가 한 소스로 만든다. 섞는 방식이 더하는 결과물은 setup.exe 하나다.

## 5. 사용자가 보는 흐름

### Windows (GUI)

1. GitHub Releases에서 `bibian-setup-<버전>.exe`를 받아 더블클릭.
2. 설치기 화면: 다음 → 설치 위치(기본 `%LOCALAPPDATA%\Programs\bibian`, 관리자 권한 없음) → 설치.
3. 설치기가 콘솔에서 `bbnc setup --installer`를 실행한다: PATH 등록, C 컴파일러 점검. 컴파일러가 없으면 설치 계획을 보여 주고 한 번 묻는다(MSYS2 + UCRT64 gcc). 진행률을 보여 준다.
4. 마지막에 hello를 실제로 컴파일·실행한 결과를 보여 준다: "bibian works" 또는 실패 이유와 할 일.
5. 끝. `.bbn` 더블클릭으로 실행, 시작 메뉴 "bibian terminal", "앱 및 기능"에서 제거.

### Windows (CLI)

`irm https://raw.githubusercontent.com/LN04-kor/bibian/release/install.ps1 | iex` → bbnc를 받아 `bbnc setup` 실행. setup.exe와 같은 결과에서 파일 연결과 시작 메뉴만 빠진다 [Claude 판단].

### Linux, macOS

`curl -fsSL https://raw.githubusercontent.com/LN04-kor/bibian/release/install.sh | sh` → OS와 CPU에 맞는 bbnc를 받아 `~/.local/bin/bbnc`에 두고 `bbnc setup` 실행.

## 6. bbnc 명령 (추가분)

```
bbnc setup [-y] [--prefix <dir>] [--no-modify-path]
bbnc uninstall [-y]
bbnc doctor [--fix] [-y]
bbnc run --pause <file.bbn>        (파일 연결용, help에는 안 나옴)
```

- `setup`: 이 bbnc를 설치 위치로 복사(이미 거기서 실행 중이면 생략), PATH 설정, `doctor --fix` 절차, smoke 컴파일. 다시 실행하면 덮어쓴다(업데이트 경로).
- `uninstall`: setup이 기록한 변경만 되돌린다(설치 기록 파일). Windows에서 setup.exe로 설치했으면 그 제거 프로그램을 띄운다 [Claude 판단].
- `doctor`: 한 화면에 bbnc 버전과 위치, PATH에 잡혔는지, C 컴파일러 위치·버전, smoke 결과를 보여 준다. 이슈 신고 때 그대로 붙여 넣을 수 있는 형식 (R13). `--fix`는 빠진 것을 설치한다.
- `-y`: 묻지 않고 진행. 시스템을 바꾸는 명령(sudo 포함)도 실행한다. tty가 없고 `-y`도 없으면 묻지 않고 실패 코드로 끝난다.
- `run --pause`: 실행이 끝나면(성공, 컴파일 오류, 런타임 오류 모두) "Press Enter to close."로 멈춘다. 더블클릭 감지 대신 명시적 옵션을 쓴다. bibian의 "명시적" 원칙과 맞고, `bbnc build`로 만든 exe 동작에 영향이 없다 [Claude 판단].
- 출력 문구는 영어(이전 결정 유지).

## 7. 동작 규칙

### 7.1 C 컴파일러

- 찾는 순서: `BBN_CC` → (Windows) MSYS2 UCRT64 gcc(`MSYS2_ROOT` 반영) → `cc`, `gcc`, `clang`.
- 사전 점검 `cc --version` + smoke 컴파일(작은 hello를 실제로 컴파일·실행). macOS의 xcrun 껍데기와 SAC 차단은 smoke로만 잡힌다 (R5).
- 설치 안내는 최소 패키지 (R6): Debian/Ubuntu `gcc libc6-dev`, Fedora `gcc glibc-devel`, Arch `gcc`, Alpine `gcc musl-dev`, openSUSE `gcc`, macOS `xcode-select --install`, Windows `winget install MSYS2.MSYS2` 후 `pacman -S mingw-w64-ucrt-x86_64-gcc`. `build-essential` 금지.
- CLI: 명령을 보여 주고, 확인(또는 `-y`) 후 실행. root가 아니면 sudo를 붙이고 sudo 프롬프트를 그대로 넘긴다. sudo가 없으면 "root로 이 명령을 실행하세요"로 끝낸다 [결정 방향 + Claude 판단].
- GUI(Windows 설치기): 한 번 확인받고 자동 설치.

### 7.2 실패 분류 (R4)

컴파일러 단계 실패를 나눠서 말한다. "bbnc bug"는 마지막 경우에만.

| 경우 | 판별 | 메시지 요지 |
|---|---|---|
| 컴파일러 실행 불가 | 프로세스 시작 실패 | 컴파일러 없음 + OS별 설치 명령, `bbnc doctor --fix` |
| 출력 위치 쓰기 실패 | 출력 경로 사전 점검, stderr 키워드 | 이 폴더에 쓸 수 없음 |
| macOS CLT 없음 | stderr에 xcrun/`xcode-select` | `xcode-select --install` |
| 실행 파일이 차단됨 | 컴파일 성공 후 실행 실패(Windows 오류 코드) | 보안 기능(SAC/백신)이 막았을 수 있음 |
| 그 밖의 컴파일 오류 | 나머지 | bbnc 버그, 신고 안내 + `bbnc doctor` 출력 첨부 |

### 7.3 PATH (R7)

| | Linux | macOS | Windows |
|---|---|---|---|
| 기본 위치 | `~/.local/bin/bbnc` | `~/.local/bin/bbnc` | `%LOCALAPPDATA%\Programs\bibian\bin\bbnc.exe` |
| PATH | 셸 설정 파일에 표시 붙은 블록 (bash, zsh, fish, profile) | `~/.zshrc`에 블록 (기본 PATH에 없음) | `HKCU\Environment\Path` 추가 + `WM_SETTINGCHANGE` |
| 끝 안내 | "새 셸을 열거나 다시 로그인" | 같음 | "새 터미널 필요"를 크게 |

- 설치 기록 `<prefix>/bin/.bibian-install`에 추가한 것만 적고 uninstall은 그것만 되돌린다. 이전 저장소의 구현(`bibian-old/src/driver/install.c`)을 재사용할 수 있다.

### 7.4 Windows 콘솔 UTF-8 (R8)

런타임이 프로그램 시작 때 콘솔 출력 코드페이지를 UTF-8로 바꾸고 끝날 때 되돌린다. bbnc 자신도 끝날 때 원래 값으로 복구한다. 그래야 `bbnc build`로 만든 exe를 직접 더블클릭해도 한글이 나온다.

### 7.5 Windows 설치기 (Inno Setup)

- 사용자 단위 설치(관리자 권한 없음).
- 하는 일: bbnc.exe 복사, `.bbn` 연결(`bbnc.exe run --pause "%1"`, 아이콘), 시작 메뉴 "bibian terminal"(PATH가 잡힌 PowerShell 창), "앱 및 기능" 제거 항목, 설치 끝에 `bbnc setup --installer`.
- `--installer`: 복사는 설치기가 했으니 건너뛰고, PATH와 컴파일러와 smoke만 한다. 제거 시 설치기가 `bbnc uninstall --installer -y`로 PATH 등 bbnc가 바꾼 것을 되돌린다 [Claude 판단].
- 다운로드 진행률(R11)은 컴파일러 설치 단계에서 bbnc가 표시한다(winget·pacman 출력 그대로).
- 코드 서명은 하지 않는다. SmartScreen 경고 대처("추가 정보 → 실행")를 설명서에 그림과 함께 넣는다 [Claude 판단].

### 7.6 Linux, macOS 바이너리

- Linux: 정적 링크(musl), x86_64와 arm64 (R3).
- macOS: universal binary (arm64 + x86_64). curl로 받으면 격리 속성이 붙지 않는다. 브라우저로 받은 경우를 위해 setup이 `com.apple.quarantine`을 지운다.

## 8. 배포 (설치기가 받을 파일을 올리는 최소 단계)

release는 보류지만 설치기는 받을 파일이 있어야 동작한다. 그래서 최소 단계만 둔다.

- 소유자가 `dev`에서 버전을 올리고 직접 태그를 단다(이전 결정: 자동화가 태그를 만들지 않음, 태그에 `v` 없음).
- 태그 push로 워크플로가 돈다: 세 OS 빌드와 테스트 → 산출물 `bbnc-linux-x64`, `bbnc-linux-arm64`, `bbnc-macos-universal`, `bbnc-windows-x64.exe`, `bibian-setup-<버전>.exe`를 GitHub Release(사전 출시)에 올린다.
- `release` 브랜치는 사용자 첫 화면이다: README(설치 3단계, 실제로 되는 것만, R1), `install.sh`, `install.ps1`. 개발 흔적 없음(이전 규칙 유지).
- 설치 스크립트는 GitHub API로 가장 최근 Release(사전 출시 포함)를 찾는다. `releases/latest`는 사전 출시를 건너뛰기 때문이다 [Claude 판단].
- Smart App Control(SAC)이 켜진 Windows는 지원하지 않는다고 README에 명시한다. 서명 없는 setup.exe와 bbnc.exe가 막히기 때문이다. 코드 서명 여부는 정식 공개 전에 다시 정한다 [결정 2026-12-06 21:03 KST]. 공개 전 관문으로 남긴다.

## 9. 개발자 setup 분리 (R2)

`tools/dev.sh setup`과 `tools/dev.ps1 setup`에서 Node.js를 뺀다(VS Code 확장 보류 중). 사용자 경로는 개발 도구(CMake, Ninja, Node)를 전혀 요구하지 않는다.

## 10. 작은 개선

- `bbnc run hello` → "did you mean 'hello.bbn'?" (R12).

## 11. 테스트

- 단위·골든: `setup --prefix <tmp> --no-modify-path -y`, `uninstall`, 셸 설정 파일 블록 추가·제거 짝(임시 HOME), 실패 분류 메시지(가짜 `BBN_CC`로 각 경우 재현), `run --pause`(stdin 입력으로 해제).
- CI: Linux(Ubuntu 최신, 20.04 컨테이너, Alpine)에서 정적 바이너리 실행, gcc 없는 컨테이너에서 doctor 안내 문구. macOS와 Windows는 `[full-ci]`와 태그 배포 때 설치·실행·제거 전체.
- 실기 확인 (소유자): Windows 11 SAC 켠 상태, 한국어 Windows에서 더블클릭 한글 출력, CLT 없는 macOS.

## 12. 검토 반영: 세부 규칙 [모두 Claude 판단]

빌더 검토에서 나온 질문을 아래처럼 정했다.

1. setup.exe는 bbnc.exe를 담고 있다. 설치기가 내려받는 "나머지"는 C 컴파일러다.
2. Windows에서 `BBN_CC`를 저장하지 않는다. 실행할 때마다 MSYS2 UCRT64 gcc를 찾고, 자식 프로세스 PATH 앞에 `ucrt64\bin`을 붙인다(DLL 로드).
3. 실패 분류를 위해 컴파일러 stderr를 임시 파일로 받아 한 번 출력한 뒤 분류한다. `proc_run`은 Windows 오류 코드(GetLastError)를 돌려주도록 바꾼다.
4. "차단됨" 판정 Windows 코드: 4551(시스템 무결성 정책), 225(바이러스), 1260(정책으로 차단), 5(접근 거부). 실기로 확인한다.
5. setup 중 smoke가 실패하면 설치는 남기고, 분류된 이유를 출력하고, 종료 코드 1. 되돌리지 않는다.
6. GUI의 "한 번 묻기"는 Inno 화면의 체크박스("C 컴파일러 설치", 기본 켬)다. 그 뒤 `bbnc setup --installer -y`.
7. uninstall은 MSYS2와 gcc를 지우지 않는다. "MSYS2는 남겨 두었습니다"와 지우는 방법을 출력한다.
8. 설치 기록에 `installer=inno`가 있으면 `bbnc uninstall`은 `{app}\unins000.exe`를 띄운다. `--installer`는 이 넘김을 건너뛴다.
9. 스크립트와 setup.exe를 섞어 쓰면 같은 위치를 쓰고 마지막 설치가 기록을 갖는다. Inno는 exe를 `{app}\bin`에 둔다.
10. macOS 셸 설정 파일 처리는 Linux와 같다(bash, zsh, fish, profile, 없으면 `.zshrc`). `-y`가 없으면 한 번 묻는다.
11. 위치 지정: install.sh는 `BIBIAN_PREFIX`, install.ps1은 `-Prefix`.
12. Release에 `SHA256SUMS`를 함께 올리고 설치 스크립트가 확인한다.
13. `run --pause`는 .bbn 파일의 폴더를 현재 폴더로 바꾼 뒤 실행한다.
14. Linux는 x64·arm64 GitHub 러너에서 Alpine 컨테이너로 `-static` 빌드. macOS는 `CMAKE_OSX_ARCHITECTURES="arm64;x86_64"`, `MACOSX_DEPLOYMENT_TARGET=11.0`, 마지막에 `codesign -s -`.
15. 태그 워크플로가 `release` 브랜치의 README, install.sh, install.ps1, `LATEST`(버전 한 줄)를 갱신한다. 원본은 `dev`의 `packaging/`에 둔다. 설치 스크립트는 GitHub API 대신 `LATEST`를 읽는다(API 시간당 60회 제한, sh에 JSON 파서 없음).
16. `doctor` 종료 코드: 모두 정상 0, 빠진 것 있으면 1. 출력은 골든 테스트로 고정.
17. `curl | sh`는 표준 입력이 파이프다. install.sh는 `/dev/tty`가 있으면 `bbnc setup </dev/tty`, 없으면 "-y로 다시 실행" 안내.
18. apt는 `apt-get update` 후 `--no-install-recommends`. Alpine은 sudo 대신 doas도 찾는다. 모르는 패키지 관리자면 "gcc와 C 표준 라이브러리 헤더를 설치하세요"로 끝낸다.
19. macOS `xcode-select --install`은 GUI 창만 띄운다. setup은 "창에서 설치를 마친 뒤 다시 실행"으로 멈춘다. SSH에서는 안내만.
20. MSYS2: `winget install --id MSYS2.MSYS2 -e --accept-source-agreements --accept-package-agreements`, 그다음 `<root>\usr\bin\bash -lc "pacman -S --needed --noconfirm mingw-w64-ucrt-x86_64-gcc"`. winget이 없으면 MSYS2 설치 페이지 안내. MSYS2 설치가 UAC 창을 띄울 수 있다고 미리 알린다(관리자 권한이 필요 없는 범위는 bibian 자신까지다).
21. 런타임 콘솔: 출력과 입력 코드페이지를 둘 다 UTF-8로, atexit와 Ctrl+C 처리기로 복구. 비정상 종료 때 남는 것은 받아들인다.
22. Windows ARM: x64 에뮬레이션으로 동작한다고 README에 적는다.
23. macOS에서 브라우저로 받은 bbnc는 Gatekeeper가 먼저 막는다. 설명서 1순위는 curl 한 줄, 브라우저로 받았으면 "설정 → 개인정보 보호 및 보안 → 그래도 열기"를 안내.
24. Inno Setup이 러너에 없으면 `choco install innosetup`.

## 13. 빌더에게 남기는 것

- C 파일 분리(이전 install.c, sys_posix.c, sys_win.c 재사용 범위 포함).
- Inno Setup 스크립트 세부, Windows 러너에서 Inno Setup 확보 방법.
- 설치 스크립트의 OS·CPU 판별과 오류 문구.
- 설명서(release README) 문장과 SmartScreen 안내 그림.

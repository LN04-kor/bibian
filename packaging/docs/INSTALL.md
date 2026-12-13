# bibian 설치와 실행

bibian 컴파일러 `bbnc`는 bibian 코드를 C로 바꾼 뒤, 컴퓨터에 있는 C 컴파일러(gcc 또는 clang)로 실행 파일을 만듭니다.
그래서 설치할 것은 두 가지입니다: **`bbnc` 실행 파일 하나**와 **C 컴파일러**. 아래 방법은 둘 다 알아서 확인합니다.

> 사전 출시(pre-release) 단계입니다. 문법과 명령은 바뀔 수 있습니다.

| OS | 지원 |
|---|---|
| Windows 10 (1903 이상), 11 | x64. ARM64는 x64 판이 에뮬레이션으로 실행됩니다. Smart App Control이 켜진 PC는 아직 지원하지 않습니다. |
| macOS 11 이상 | Intel, Apple silicon (universal) |
| Linux | x86_64, aarch64. 정적 링크라 배포판과 glibc/musl 버전에 상관없이 실행됩니다. |

## 1. 설치

### Windows

**설치기 (권장)**

1. [Releases](https://github.com/LN04-kor/bibian/releases)에서 가장 위 버전의 `bibian-setup-<버전>.exe`를 받습니다.
2. 실행합니다. "Windows의 PC 보호" 창이 뜨면 **추가 정보 → 실행**을 누릅니다. (서명하지 않은 프로그램이라 뜨는 창입니다.)
3. **Install a C compiler if missing**을 켠 채로 진행합니다. C 컴파일러가 없으면 MSYS2 gcc를 받아 설치합니다. 수백 MB이고 몇 분 걸리며, 관리자 확인 창이 한 번 뜹니다.

설치가 끝나면:
- `.bbn` 파일을 두 번 클릭하면 실행됩니다. 끝나면 창이 키를 누를 때까지 남아 있습니다.
- 시작 메뉴의 **bibian terminal**은 `bbnc`를 바로 쓸 수 있는 PowerShell 창을 엽니다.
- 새로 연 PowerShell에서도 `bbnc`를 쓸 수 있습니다.

**PowerShell 한 줄 설치 (설치기 없이)**

```powershell
irm https://raw.githubusercontent.com/LN04-kor/bibian/release/install.ps1 | iex
```

### macOS

1. 터미널을 엽니다 (Spotlight에서 "터미널").
2. 다음을 붙여 넣고 엔터를 누릅니다.
   ```sh
   curl -fsSL https://raw.githubusercontent.com/LN04-kor/bibian/release/install.sh | sh
   ```
3. C 컴파일러가 없으면 Apple의 **Command Line Tools** 설치 창이 뜹니다. **설치**를 누르고, 끝나면 `bbnc doctor`로 확인합니다.

### Linux

1. 터미널을 엽니다.
2. 다음을 붙여 넣고 엔터를 누릅니다.
   ```sh
   curl -fsSL https://raw.githubusercontent.com/LN04-kor/bibian/release/install.sh | sh
   ```
3. C 컴파일러가 없으면 설치할지 묻습니다 (apt, dnf, pacman, zypper, apk). 관리자 암호가 필요합니다.

### 설치 옵션

| 무엇 | 방법 |
|---|---|
| 묻지 않고 설치 | `... \| sh -s -- -y` (Windows: `$env:BIBIAN_YES=1` 뒤 한 줄 설치) |
| 설치 폴더 바꾸기 | `BIBIAN_PREFIX=<폴더>` (기본: Linux/macOS `~/.local` → `~/.local/bin/bbnc`, Windows `%LOCALAPPDATA%\Programs\bibian`) |
| 특정 버전 설치 | `BIBIAN_VERSION=<버전>` (기본: 최신) |

이미 받은 `bbnc` 파일이 있다면 `bbnc setup`으로 같은 설치를 할 수 있습니다 (`bbnc help setup`).

### 여러 버전 설치와 업데이트

0.0.9-alpha.1부터 제공되는 `bbnc`를 일반 설치하면 버전별로 컴파일러를 내려받아 선택할 수 있습니다.

```sh
bbnc toolchain available
bbnc toolchain install 0.0.8-alpha.2
bbnc toolchain list
bbnc toolchain default 0.0.8-alpha.2
bbnc toolchain run default run hello.bbn
bbnc toolchain check
bbnc toolchain update
```

- `available`은 공개 GitHub 릴리스 목록에서 현재 플랫폼의 바이너리와 체크섬이 모두 있는 버전을 최신순으로 표시합니다. 사전 출시도 포함합니다. `install`에 버전을 생략하면 이 목록의 최신 버전을 설치합니다.
- `list`는 로컬 설치 목록입니다. `default`는 기준 버전을 보여 주고, 버전을 지정하면 이미 설치된 버전을 기준으로 저장합니다. 설정 전에는 현재 실행한 `bbnc`가 기준입니다.
- 기본 설치 경로의 `bbnc`는 런처 역할도 합니다. `toolchain default <버전>` 또는 성공한 `toolchain update` 이후에는 같은 PATH의 `bbnc version`, `bbnc run`, `bbnc build`가 선택한 버전을 실행합니다. `bbnc toolchain`은 계속 설치된 런처에서 처리합니다.
- 0.0.9-alpha.2부터는 선택 파일을 읽을 수 없거나 선택된 실행 파일이 사라졌을 때 `bbnc toolchain default --reset`으로 복구할 수 있습니다. 선택만 지우고 설치된 버전들은 그대로 둡니다. 이후 PATH의 `bbnc`는 런처에 포함된 컴파일러를 실행합니다.
- `check`와 `update`는 기준 버전과 같은 채널에서 새 버전을 찾습니다. 정식 버전은 정식 릴리스만 보고, 프리릴리스 버전은 정식과 프리릴리스를 모두 봅니다. `install`의 버전을 생략해도 이 정책을 따릅니다. `available`과 태그를 직접 지정하는 설치는 두 채널을 모두 지원합니다.
- `update`는 PATH가 이 설치의 런처를 가리킬 때 실행합니다. 새 릴리스의 체크섬 검증과 설치가 끝나면 선택을 바꿉니다. 설치가 실패하면 기존 선택을 계속 사용합니다.
- 설치된 바이너리는 `versions/<버전>/bin`에 둡니다. 설치 위치를 변경했다면 설치와 `bbnc` 실행에 같은 `BIBIAN_PREFIX`를 지정합니다. 직접 버전을 지정하려면 `bbnc toolchain run 0.0.8-alpha.2 version`처럼 실행합니다.
- 설치 스크립트를 직접 사용할 때는 `BIBIAN_VERSION`과 함께 Linux/macOS에서 `--managed`, Windows에서 `-Managed` 또는 `BIBIAN_MANAGED=1`을 지정합니다.

## 2. 설치 확인

새 터미널을 열고:

```sh
bbnc doctor
```

`bbnc`의 위치, PATH에 들어 있는지, 쓰는 C 컴파일러, 작은 테스트 프로그램의 컴파일·실행 결과를 보여 줍니다. 모두 정상이면 종료 코드 0입니다.
빠진 것이 있으면 `bbnc doctor --fix`가 C 컴파일러 설치 명령을 보여 주고 한 번 묻습니다.

## 3. 첫 프로그램

`hello.bbn` 파일을 만듭니다. 메모장, VS Code 등 **일반 텍스트 편집기**를 씁니다.
macOS의 텍스트 편집기는 기본이 서식 있는 문서(RTF)라서, **포맷 → 일반 텍스트로 만들기**를 먼저 눌러야 합니다. 따옴표가 `“ ”`로 바뀌면 오류가 납니다.

```bbn
use std::io

void Main() {
    io::PrintLn("hello, bibian")
}
```

```sh
bbnc run hello.bbn
```

```output
hello, bibian
```

## 4. 명령

| 명령 | 하는 일 |
|---|---|
| `bbnc run <파일.bbn> [인자...]` | 컴파일하고 바로 실행합니다. 파일 뒤의 인자는 프로그램에 넘어갑니다. 종료 코드는 프로그램의 것입니다. 임시 폴더를 쓰고 아무것도 남기지 않습니다. |
| `bbnc build <파일.bbn> [-o <이름>]` | 실행 파일을 만듭니다. `-o`가 없으면 파일 이름을 따릅니다 (`hello.bbn` → `hello`, Windows는 `hello.exe`). |
| `bbnc check <파일.bbn>` | 오류와 경고만 검사합니다. 오류가 없으면 종료 코드 0. `--json`을 붙이면 편집기용 JSON으로 표준 출력에 씁니다. |
| `bbnc copies <파일.bbn>` | 깊은 복사(`=`)와 이동(`<-`)이 일어나는 곳을 모두 보여 줍니다. |
| `bbnc doctor [--fix]` | 설치 상태 확인 (`--fix`: 빠진 C 컴파일러 설치) |
| `bbnc setup` / `bbnc uninstall` | 이 `bbnc`를 설치 / 제거 |
| `bbnc help [명령]` | 명령별 도움말 |
| `bbnc version` | 버전 |

## 5. 환경 변수

| 변수 | 뜻 | 기본 |
|---|---|---|
| `BBN_CC` | 쓸 C 컴파일러 | `cc` (Windows `gcc`) |
| `BBN_CFLAGS` | C 컴파일러에 더 넘길 옵션 | 없음 (`bbnc run`은 `-std=c11 -O1`, `bbnc build`는 `-std=c11 -O2` 뒤에 붙습니다) |

## 6. 문제 해결

| 증상 | 해결 |
|---|---|
| `bbnc`를 찾을 수 없음 (`command not found`, `인식되지 않습니다`) | 설치 후 **새 터미널**을 엽니다. 그래도 안 되면 `bbnc doctor`가 알려 주는 폴더(Linux/macOS는 `~/.local/bin`)를 PATH에 넣습니다. |
| `error: C compiler 'cc' was not found` 등 C 컴파일러 오류 | `bbnc doctor`로 무엇이 빠졌는지 보고 `bbnc doctor --fix`로 설치합니다. 메시지별 설명은 [ERRORS.md](ERRORS.md)의 "C 컴파일러 오류"에 있습니다. |
| `the compiled program could not be started` (Linux) | 임시 폴더(`/tmp`)가 프로그램 실행을 막아 둔 경우입니다. `TMPDIR`을 다른 폴더로 바꾸거나 `bbnc build`로 만든 뒤 직접 실행합니다. |
| Windows "PC 보호" 창 | 서명되지 않은 프로그램이라 뜹니다. **추가 정보 → 실행**. |
| macOS "확인되지 않은 개발자" | 시스템 설정 → 개인정보 보호 및 보안에서 **그래도 열기**. |
| Smart App Control이 켜진 Windows | 지금은 지원하지 않습니다. 서명되지 않은 `bbnc`와 `bbnc`가 만든 프로그램이 막힙니다. |
| `error[L0001]: unexpected character` 가 첫 줄부터 남 | 파일이 일반 텍스트가 아닙니다 (서식 있는 문서, 둥근 따옴표). 위 3절을 봅니다. |

## 7. 업데이트와 제거

- **업데이트**: 설치할 때와 같은 방법을 다시 실행합니다. 새 버전으로 바뀌고 설정은 그대로입니다.
- **제거**
  - Windows 설치기로 설치했다면: 설정 → 앱에서 **bibian** 제거.
  - 그 밖에는: `bbnc uninstall`. `setup`이 바꾼 PATH만 되돌립니다. 설치했던 C 컴파일러는 남겨 둡니다.

## 다음 문서

- [GRAMMAR.md](GRAMMAR.md): 문법
- [ERRORS.md](ERRORS.md): 오류 메시지와 고치는 법
- [VSCODE.md](VSCODE.md): VS Code에서 쓰는 법 (확장 설치, 오류 표시, 실행)

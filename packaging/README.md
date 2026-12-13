# bibian

bibian은 비용이 코드에 그대로 드러나는 작은 시스템 프로그래밍 언어입니다.
`bbnc`가 bibian 코드를 C로 바꾸고, 컴퓨터에 있는 C 컴파일러(gcc 또는 clang)로 실행 파일을 만듭니다.

> 아직 사전 출시(pre-release) 단계입니다. 문법과 명령은 바뀔 수 있습니다.

## 문서

| 문서 | 내용 |
|---|---|
| [INSTALL.md](docs/INSTALL.md) | 설치, 명령, 환경 변수, 설치 문제 해결, 제거 |
| [GRAMMAR.md](docs/GRAMMAR.md) | 언어 문법 전체와 표준 라이브러리 |
| [ERRORS.md](docs/ERRORS.md) | 오류 메시지와 고치는 법 (컴파일, 실행 중, C 컴파일러, 명령) |
| [VSCODE.md](docs/VSCODE.md) | VS Code 확장 설치, 오류·경고 표시, 실행 버튼 |

## 설치

### Windows (10 버전 1903 이상, 11)

1. [Releases](https://github.com/LN04-kor/bibian/releases)에서 가장 위 버전의 `bibian-setup-<버전>.exe`를 받습니다.
2. 실행합니다. "Windows의 PC 보호" 창이 뜨면 **추가 정보 → 실행**을 누릅니다.
3. "Install a C compiler if missing"을 켠 채로 진행합니다. C 컴파일러가 없으면 MSYS2 gcc를 받아 설치합니다(수백 MB, 몇 분 걸리며 관리자 확인 창이 한 번 뜹니다).

설치가 끝나면 `.bbn` 파일을 두 번 클릭해 실행할 수 있고, 새로 연 PowerShell에서 `bbnc`를 쓸 수 있습니다.
시작 메뉴의 **bibian terminal**은 바로 `bbnc`를 쓸 수 있는 PowerShell 창을 엽니다.

설치기 없이 PowerShell로 설치하려면:

```powershell
irm https://raw.githubusercontent.com/LN04-kor/bibian/release/install.ps1 | iex
```

### macOS (11 이상, Intel과 Apple silicon)

1. 터미널을 엽니다.
2. 다음을 붙여 넣습니다.
   ```sh
   curl -fsSL https://raw.githubusercontent.com/LN04-kor/bibian/release/install.sh | sh
   ```
3. C 컴파일러가 없으면 Apple의 Command Line Tools 설치 창이 뜹니다. **설치**를 누르고, 끝나면 `bbnc doctor`로 확인합니다.

### Linux (x86_64, aarch64)

1. 터미널을 엽니다.
2. 다음을 붙여 넣습니다.
   ```sh
   curl -fsSL https://raw.githubusercontent.com/LN04-kor/bibian/release/install.sh | sh
   ```
3. C 컴파일러가 없으면 설치할지 묻습니다(apt, dnf 등, 관리자 암호가 필요합니다).

묻지 않고 설치하려면 `| sh -s -- -y`를 씁니다. 설치 위치는 `~/.local/bin/bbnc`이고, `BIBIAN_PREFIX=<폴더>`로 바꿀 수 있습니다.

## 첫 프로그램

`hello.bbn`:

```
use std::io

void Main() {
    io::PrintLn("hello, bibian")
}
```

```sh
bbnc run hello.bbn
```

### 입력 받기

`io::Scan()`은 엔터까지 한 줄을 읽습니다. 숫자는 `try ToType(s, int)`, `try ToType(s, float)`로 바꿉니다. 글자가 숫자가 아닐 수 있으니 `try`와 `or`로 실패를 처리합니다. 한 줄에 여러 값을 넣으면 `text::Split`으로 나눕니다.

```
use std::io
use std::text

void Main() {
    io::Print("나이: ")
    int age = 0
    age = try ToType(io::Scan(), int) or (str why) {
        io::PrintLn("숫자를 넣어 주세요: ", why)
        return
    }
    io::PrintLn("내년에 ", age + 1, "살")

    io::Print("숫자들: ")
    str[] w <- text::Split(io::Scan(), " ")
    int sum = 0
    loop range(int i = 0 until w.Len()) {
        sum = sum + (try ToType(w[i], int) or 0)
    }
    io::PrintLn("합계 ", sum)
}
```

입력이 끝났는데 읽으면 프로그램은 오류 위치를 알려 주고 끝납니다. 끝인지는 `io::AtEnd()`로 먼저 확인합니다.

## 자주 쓰는 명령

| 명령 | 하는 일 |
|------|---------|
| `bbnc run <파일.bbn> [인자...]` | 컴파일하고 바로 실행 |
| `bbnc build <파일.bbn> [-o <이름>]` | 실행 파일 만들기 |
| `bbnc check <파일.bbn>` | 오류만 검사 |
| `bbnc doctor` | bbnc와 C 컴파일러가 동작하는지 확인 |
| `bbnc doctor --fix` | 빠진 것(C 컴파일러) 설치 |
| `bbnc help <명령>` | 명령별 도움말 |

## 문제 해결

- **`bbnc`를 찾을 수 없다고 나옴**: 설치 후 새 터미널(새 PowerShell 창)을 엽니다. 그래도 안 되면 `bbnc doctor`가 알려 주는 폴더를 PATH에 넣습니다. Linux/macOS는 `~/.local/bin`입니다.
- **C 컴파일러 오류**: `bbnc doctor`로 무엇이 빠졌는지 보고 `bbnc doctor --fix`로 설치합니다.
- **"the compiled program could not be started" (Linux)**: 임시 폴더(`/tmp`)가 프로그램 실행을 막아 둔 경우입니다. `TMPDIR`을 다른 폴더로 바꾸거나 `bbnc build`로 만든 뒤 직접 실행합니다.
- **Windows "PC 보호" 창**: 서명되지 않은 프로그램이라 뜹니다. **추가 정보 → 실행**을 누릅니다.
- **macOS에서 "확인되지 않은 개발자"**: 시스템 설정 → 개인정보 보호 및 보안에서 **그래도 열기**를 누릅니다.
- **Smart App Control(스마트 앱 컨트롤)이 켜진 Windows**: 지금은 지원하지 않습니다. 서명되지 않은 bbnc와 bbnc가 만든 프로그램이 막힙니다.
- **Windows ARM64**: x64 판이 에뮬레이션으로 실행됩니다.

## 제거

- Windows: 설정 → 앱에서 **bibian**을 제거합니다. PowerShell 설치였다면 `bbnc uninstall`.
- macOS, Linux: `bbnc uninstall`. 설치했던 C 컴파일러는 남겨 둡니다.

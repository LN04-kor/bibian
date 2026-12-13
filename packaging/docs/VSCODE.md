# VS Code에서 bibian 쓰기

VS Code 확장 **Bibian**을 설치하면 `.bbn` 파일에 색이 입혀지고, 오류와 경고가 편집기에 밑줄로 보이며, ▶ 버튼으로 바로 실행됩니다.
컴파일러(`bbnc`)와 C 컴파일러가 없으면 확장이 설치까지 도와줍니다.

> 사전 출시(pre-release) 단계입니다. 확장은 지금 **Open VSX**에만 올라가 있습니다 (VSCodium, Cursor 등에서 검색됨).
> Microsoft VS Code의 확장 검색에는 아직 나오지 않으므로, 그 경우 아래 "파일로 설치"를 씁니다.

## 1. 확장 설치

**마켓에서 (Open VSX를 쓰는 편집기)**

1. 왼쪽의 확장(Extensions) 아이콘을 누릅니다 (`Ctrl+Shift+X`, macOS `Cmd+Shift+X`).
2. `bibian`을 검색해 **Bibian** (게시자 `bibian`)을 설치합니다. 사전 출시판이라 **Switch to Pre-Release**가 보이면 누릅니다.

**파일로 설치 (Microsoft VS Code)**

1. [Releases](https://github.com/LN04-kor/bibian/releases)에서 제목이 **VS Code 확장 <버전>**인 항목을 찾아 `bibian-vscode-v<버전>.vsix`를 받습니다. (bibian 본체 Release와 따로 있습니다.)
2. 확장 화면 오른쪽 위 `…` → **Install from VSIX…** → 받은 파일을 고릅니다.

## 2. 컴파일러 설치

`.bbn` 파일을 처음 열 때 `bbnc`가 없으면 오른쪽 아래에 알림이 뜹니다.

| 단추 | 하는 일 |
|---|---|
| **Install** | VS Code 터미널 **Bibian Install**이 열리고 공식 설치 스크립트가 실행됩니다. `bbnc`를 받은 뒤 C 컴파일러가 없으면 그것도 설치합니다. 진행 과정이 모두 터미널에 보입니다. |
| **Choose bbnc…** | 이미 받아 둔 `bbnc` 파일을 직접 고릅니다. 설정 `bibian.bbncPath`에 저장됩니다. |
| **Later** | 아무것도 하지 않습니다. 명령 팔레트(`Ctrl+Shift+P`)의 **Bibian: Install bbnc and a C Compiler**로 언제든 다시 할 수 있습니다. |

설치가 끝나 `bbnc`가 생기면 "Bibian is installed" 알림이 뜨고, 열린 파일을 바로 검사합니다.

OS별로 알아 둘 것:

- **Windows**: C 컴파일러로 MSYS2 gcc를 받습니다. 수백 MB이고 몇 분 걸리며, 관리자 확인 창이 한 번 뜹니다.
- **macOS**: Xcode 명령줄 도구 설치 창이 뜹니다. 그 창의 **설치**를 눌러 끝낸 뒤 VS Code로 돌아옵니다.
- **Linux**: C 컴파일러 설치에는 관리자 권한이 필요합니다. 터미널에 나오는 `sudo apt-get ...` 명령을 그대로 실행합니다.

## 3. 첫 프로그램

1. 폴더를 열고 (**File → Open Folder**) `hello.bbn` 파일을 만듭니다.
2. 다음을 붙여 넣습니다.

   ```bbn
   use std::io

   void Main() {
       io::PrintLn("hello, bibian")
   }
   ```

   ```output
   hello, bibian
   ```

3. 편집기 오른쪽 위의 ▶ 버튼을 누르거나 `Ctrl+F5`(macOS `Cmd+F5`)를 누릅니다.
   저장하지 않았으면 먼저 저장하고, 터미널 **Bibian**에서 파일이 있는 폴더로 이동한 뒤 `bbnc run hello.bbn`을 실행합니다.
   `io::Scan`처럼 입력을 받는 프로그램도 그 터미널에서 입력합니다.

## 4. 오류와 경고

입력을 잠시(0.5초) 멈추거나 저장하면 `bbnc check`가 파일을 검사합니다. 저장하지 않은 내용도 검사합니다.

- 오류는 빨간 밑줄, 경고는 노란 밑줄로 보입니다. 밑줄에 마우스를 올리면 메시지가 나옵니다.
- **문제(Problems)** 창(`Ctrl+Shift+M`)에 모든 오류가 모입니다. 줄을 누르면 그 위치로 갑니다.
- 메시지 옆의 코드(예: `R0002`)를 누르면 [ERRORS.md](ERRORS.md)가 열립니다. 코드로 찾아 고치는 법을 봅니다.
- 편집기와 터미널의 `bbnc check`는 같은 규칙으로 같은 오류를 보입니다 (앞 단계에 오류가 있으면 뒤 단계는 보이지 않음, 한 줄에 오류 하나, 최대 50줄).
- `use "x.bbn"`으로 가져온 다른 파일의 오류는 그 파일에 표시됩니다.

## 5. 설정

**File → Preferences → Settings**에서 `bibian`을 검색합니다.

| 설정 | 기본 | 뜻 |
|---|---|---|
| `bibian.bbncPath` | (빈 값) | 쓸 `bbnc`의 경로. 비우면 PATH, 그다음 기본 설치 폴더(Linux/macOS `~/.local/bin`, Windows `%LOCALAPPDATA%\Programs\bibian\bin`)에서 찾습니다. |
| `bibian.checkOnType` | 켜짐 | 입력 중에도 검사합니다. 끄면 열 때와 저장할 때만 검사합니다. |

## 6. 문제 해결

| 증상 | 해결 |
|---|---|
| 설치했는데도 "bbnc was not found" 알림 | 다른 폴더에 설치했다면 **Choose bbnc…**로 직접 고릅니다. 설치 터미널에 오류가 있었다면 그 메시지를 [INSTALL.md](INSTALL.md)의 문제 해결에서 찾습니다. |
| 오류가 하나도 안 보임 | 파일 확장자가 `.bbn`인지, 오른쪽 아래 언어 표시가 **Bibian**인지 봅니다. 새 파일(제목 없음)은 저장해야 검사합니다. |
| 오른쪽 아래(상태 표시줄)에 ⚠ Bibian | 검사가 실패했거나 2초를 넘었습니다. 누르면 **출력(Output) → Bibian**에 이유가 보입니다. |
| ▶ 실행이 C 컴파일러 오류로 끝남 | 명령 팔레트의 **Bibian: Check Installation**이 `bbnc doctor`를 실행해 무엇이 빠졌는지 알려 줍니다. `bbnc doctor --fix`로 설치합니다. |
| `Ctrl+F5`가 다른 동작을 함 | `.bbn` 파일이 활성 편집기일 때만 bibian 실행입니다. 키보드 단축키 설정에서 `bibian.run`을 다른 키로 바꿀 수 있습니다. |

## 7. 업데이트와 제거

- **확장**: 확장 화면에서 업데이트하거나 제거합니다.
- **bbnc**: 명령 팔레트의 **Bibian: Install bbnc and a C Compiler**를 다시 실행하면 최신판으로 바뀝니다. 제거는 [INSTALL.md](INSTALL.md)의 7절을 봅니다. 확장을 지워도 `bbnc`와 C 컴파일러는 남습니다.

## 다음 문서

- [INSTALL.md](INSTALL.md): 터미널에서 설치와 명령
- [GRAMMAR.md](GRAMMAR.md): 문법
- [ERRORS.md](ERRORS.md): 오류 메시지와 고치는 법

# VS Code 확장 설계 (0.1.0)

작성 2026-12-13. 상태: 소유자 검토 대기.

## 1. 의도

0.1.0의 정의(소유자, 2026-12-12)는 "VS Code GUI와 터미널에서 일반 도구처럼 설치되고, 문법 오류와 경고가 제대로 보이는 것"이다.
터미널 쪽(install.sh/ps1, `bbnc setup`, `bbnc toolchain`)은 이미 있다. 이 문서는 VS Code 쪽을 정한다.

소유자가 예전에 겪은 불편은 ".vsix 파일을 직접 받아 설치"였다. 그래서 확장은 마켓에서 검색해 설치할 수 있어야 한다.

## 2. 목표, 비목표, 반목표

**목표**
- 확장 하나만 설치한 사용자가 VS Code 안에서 bbnc와 C 컴파일러까지 설치를 끝낼 수 있다 (소유자 결정 B, 2026-12-13).
- `.bbn` 파일에 문법 색칠이 된다.
- 오류와 경고가 편집기에 밑줄과 "문제" 패널로 보인다. 저장하지 않은 내용도 잠시 멈추면 검사한다.
- ▶ 버튼 하나로 현재 파일을 실행하고 결과를 터미널에서 본다.
- VS Code Marketplace와 Open VSX에서 설치할 수 있다.

**비목표 (0.1.0에서 하지 않는다)**
- 자동완성, 정의로 이동, 이름 바꾸기, 호버 정보 (LSP, 소유자 선택 "1만", 2026-12-13)
- 디버거, 포매터, 코드 조각(snippets)
- 확장 안에 bbnc를 넣어 배포하는 것

**반목표 (이렇게 되면 실패)**
- 편집기와 터미널의 오류가 다르다. 판단은 언제나 bbnc가 하고, 확장은 표시만 한다.
- 확장이 사용자 모르게 시스템을 바꾼다. 설치는 항상 사용자가 버튼을 눌러 시작하고, 진행은 보이는 터미널에서 한다.
- 입력할 때마다 편집기가 느려진다.

## 3. 제약

- bbnc는 C로 만든 단일 실행 파일이고, 진단 우선순위 규칙이 정해져 있다 (단계 차단, 한 줄에 오류 하나, 최대 50줄).
- 확장 API는 TypeScript/JavaScript뿐이다. 저장소에 Node는 컴파일러 개발 도구로만 쓰지 않는다 (확장 폴더 안에서만).
- 배포 토큰은 소유자가 만들어 GitHub 저장소 Secrets에 `OVSX_TOKEN`(등록됨), `VSCE_TOKEN`(아직 없음)으로 넣는다. 토큰이 없으면 배포 단계만 멈추고 나머지는 진행한다.
- Windows 사용자는 대부분 PowerShell 5.1이고, C 컴파일러는 MSYS2 UCRT64 gcc다 (`bbnc doctor --fix`가 winget으로 설치).

## 4. 검토한 방식

| 방식 | 내용 | 장점 | 단점 |
|---|---|---|---|
| **1. 얇은 확장 + bbnc 명령 호출 (선택)** | TS 수백 줄. 색칠, `bbnc check --json`, 실행, 설치 | 판단이 한 곳(bbnc). 작다 | 검사할 때마다 프로세스 하나 (check가 수 ms라 문제 없음) |
| 2. `bbnc lsp` (C로 만든 언어 서버) | bbnc가 상주하며 JSON-RPC | 자동완성 등으로 가는 정석 | 작업량 몇 배. 0.1.0에 불필요 |
| 3. OS별 bbnc를 확장에 넣음 | 다운로드 없음 | 첫 실행이 빠름 | OS별 확장 빌드, `bbnc toolchain`과 버전 충돌 |

소유자 선택: 1 (2026-12-13 "1만 하자"). 나중에 2로 옮겨도 색칠, 설치, 실행은 그대로 쓴다.

## 5. 설계

### 5.1 bbnc 쪽 (C)

- `bbnc check --json <file>` (구현됨, 작업 브랜치 b3ab4e1): 표준 출력에 JSON 하나.
  `{"diagnostics": [{"file", "line", "col", "endLine", "endCol", "severity", "code", "message"}], "hidden": N}`.
  줄과 열은 1부터. 종료 코드 0 = 오류 없음, 1 = 오류 있음, 2 = 명령 잘못, 3 = 메모리 부족.
- **추가:** `bbnc check --json --stdin <file>`: 파일 내용은 표준 입력에서 읽고, 경로와 `use "x.bbn"` 기준 폴더는 `<file>`로 한다.
  저장하지 않은 버퍼 검사에 쓴다. 다른 파일(`use`로 가져온 것)은 디스크에서 읽는다.
- 열(col)은 유니코드 문자(코드 포인트) 단위다 (`source_line_col`, 탭도 한 칸). VS Code는 UTF-16 단위이므로, 확장이 그 줄의 글자를 보고 바꾼다 (BMP 밖 문자만 2칸).

### 5.2 확장 (`editors/vscode/`, TypeScript)

이름 `bibian`, 표시 이름 "Bibian", publisher(Open VSX namespace) `bibian` → `bibian.bibian` (소유자 2026-12-13). 버전은 bbnc와 따로 매긴다.

**문법 색칠:** TextMate 문법 (`syntaxes/bibian.tmLanguage.json`). 키워드, 타입, 문자열과 이스케이프, 숫자(`0x`, `0b`), 주석, `::` 모듈 경로, `<-`, `pubSOF`/`pubEOF`.
`language-configuration.json`: `//` 주석, 괄호 쌍, 자동 닫기.

**bbnc 찾기 (순서):**
1. 설정 `bibian.bbncPath`
2. PATH의 `bbnc`
3. 기본 설치 위치: `~/.local/bin/bbnc`, Windows는 `%LOCALAPPDATA%\Programs\bibian\bin\bbnc.exe`
   (설치 직후에는 VS Code가 새 PATH를 모르므로 3이 필요하다)

**설치 (bbnc가 없을 때):**
- 알림: "bibian 컴파일러(bbnc)가 없습니다. [설치] [경로 지정] [나중에]".
- [설치]를 누르면 VS Code 터미널을 열고 공식 설치 명령을 보이게 실행한다.
  - Linux/macOS: `curl -fsSL https://raw.githubusercontent.com/LN04-kor/bibian/release/install.sh | sh -s -- -y`
  - Windows: `$env:BIBIAN_YES=1; irm https://raw.githubusercontent.com/LN04-kor/bibian/release/install.ps1 | iex`
- 설치 스크립트가 `bbnc setup`을 부르고, 그 안에서 C 컴파일러를 확인하고 설치한다 (기존 `doctor --fix` 로직). Linux에서 apt에 root가 필요하면 그 안내가 같은 터미널에 나온다.
- 터미널이 끝나면 확장이 bbnc를 다시 찾고, 찾으면 "설치 완료"를 알리고 열린 파일을 검사한다.
- 명령 팔레트 "Bibian: Check Installation"은 `bbnc doctor`를 터미널에서 실행한다.

**진단:**
- 열 때, 저장할 때, 입력이 500ms 멈췄을 때 `bbnc check --json --stdin <file>`을 실행한다. 버퍼 내용은 표준 입력으로 보낸다.
- 같은 파일에 앞선 검사가 아직 돌고 있으면 그것을 취소한다. 2초가 넘으면 끊고 상태 표시줄에 알린다.
- 결과를 `DiagnosticCollection`에 넣는다. 다른 파일(`use`) 위치의 진단은 그 파일에 붙인다.
- 코드(`R0002` 등)를 누르면 ERRORS 문서의 해당 항목으로 간다.
- `hidden`이 0보다 크면 마지막에 "50줄 넘는 오류가 더 있음" 정보를 하나 붙인다.
- 종료 코드 2·3이나 JSON이 아닌 출력이면 진단을 지우지 않고, 출력 채널 "Bibian"에 기록한 뒤 상태 표시줄에 경고를 띄운다.

**실행:**
- 편집기 제목 줄의 ▶ 버튼과 명령 "Bibian: Run File". 저장하지 않았으면 먼저 저장한다.
- "Bibian" 터미널에서 파일이 있는 폴더로 이동해 `bbnc run <file>`을 실행한다. 입력(`io::Scan`)도 그 터미널에서 받는다.

**설정:** `bibian.bbncPath`, `bibian.checkOnType` (기본 켜짐).

### 5.3 테스트

- bbnc: `cli/check_json*` (구현됨), `--stdin` 테스트 추가.
- 확장: 단위 테스트(JSON → 진단 변환, 열 변환, bbnc 찾기 순서)는 Node만으로 돌린다. 통합 테스트(`@vscode/test-electron`)는 Linux CI에서 xvfb로 실제 VS Code를 띄워, `.bbn`을 열면 진단이 생기는지 확인한다.
- 설치 흐름은 자동 테스트가 어렵다. 깨끗한 Docker(Linux)에서 수동으로 한 번, 소유자가 Windows에서 한 번 확인한다.

### 5.4 배포

- CI job `vscode`: 확장 빌드, 테스트, `vsce package`로 .vsix 만들기. .vsix는 산출물로 올려서, 토큰 전에도 소유자가 받아 시험할 수 있게 한다.
- 태그 `vscode-v*`를 달면 태그 버전과 `package.json` 버전을 비교하고, 테스트를 통과하면 공식 CLI로 올린다: `ovsx create-namespace bibian`(이미 있으면 넘어감) 후 `ovsx publish`(OVSX_TOKEN), `VSCE_TOKEN`이 있으면 `vsce publish`. 제3자 action은 쓰지 않는다.

## 6. 남은 결정

- Marketplace 토큰 (소유자): 아직 없다. 그동안은 Open VSX에만 올린다 (VSCodium, Cursor 등에서 검색됨, Microsoft VS Code 검색에는 안 나옴).
- 아이콘 (소유자, 선택): 없으면 기본 아이콘으로 낸다.

## 7. 구현하는 쪽에 맡기는 것

- TextMate 정규식의 세부 사항, 확장 폴더 구조, 번들러 사용 여부 (가능하면 의존성 없이 `tsc`만).
- 터미널 종료 감지 방식 (`onDidCloseTerminal` 또는 shell integration).

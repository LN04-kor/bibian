# bibian

예측 가능한 명시적인 비용만을, 매우 간단하고 명확한 문법으로 제시하는 언어입니다. `bbnc`가 `.bbn` 파일을 C로 바꿔 컴파일합니다.

> 0.0.x는 실험 단계입니다. 문법과 동작이 예고 없이 바뀔 수 있습니다.

## 설치

압축을 푼 폴더에서 운영체제에 맞게 하나만 하면 됩니다. 설치가 C 컴파일러를 확인하고, 없으면 설치할지 묻습니다. 그다음 `bbnc`를 사용자 폴더에 복사하고 PATH에 넣습니다.

**Windows**

1. `bin\windows-x64\bbnc.exe`를 더블클릭합니다.
2. "Install bibian for this user?"에 Enter를 누릅니다.
3. 새 터미널을 엽니다.

**Linux**

```
./bin/linux-x64/bbnc self install
```

**macOS**

```
xattr -d com.apple.quarantine bin/macos-arm64/bbnc
./bin/macos-arm64/bbnc self install
```

첫 줄은 macOS가 내려받은 파일에 붙이는 실행 차단 표시를 지웁니다.

설치가 끝나면 **새 터미널**을 열고 확인합니다.

```
bbnc doctor
```

`everything works.`가 나오면 준비가 끝난 것입니다.

## 첫 프로그램

`hello.bbn`:

```
use std.io

void Main() {
    io.PrintLn("hello, bibian")
}
```

```
bbnc run hello.bbn
```

더 많은 예제는 `examples/`에 있습니다. 예: `cd examples` 후 `bbnc run wordcount.bbn` (같은 폴더의 input.txt를 읽습니다)

## 자주 쓰는 명령

```
bbnc run hello.bbn        컴파일하고 실행
bbnc build hello.bbn      실행 파일 만들기
bbnc check hello.bbn      오류만 검사
bbnc copies hello.bbn     깊은 복사와 이동 위치 보기
bbnc help                 도움말 (bbnc help <명령>)
```

## 문제 해결

| 증상 | 해결 |
|---|---|
| `bbnc`를 찾을 수 없다 (command not found) | 설치 후 **새 터미널**을 열었는지 확인하세요. 그래도 안 되면 설치 폴더(Linux/macOS `~/.local/bin`, Windows `%LOCALAPPDATA%\Programs\bibian\bin`)의 `bbnc`로 `bbnc self install`을 다시 실행하세요 |
| `the C compiler does not work` | `bbnc doctor --fix`를 실행하면 C 컴파일러 설치를 제안합니다 |
| Windows에서 MSYS2를 막 설치했는데 gcc 설치가 실패한다 | 시작 메뉴의 "MSYS2 UCRT64"를 한 번 열어 `pacman -Syu`를 실행한 뒤, `bbnc doctor --fix`를 다시 실행하세요 |
| macOS에서 "확인되지 않은 개발자" 경고 | 위 설치의 `xattr` 줄을 먼저 실행하세요 |
| 새 버전으로 바꾸고 싶다 | 새 버전을 받아 같은 방법으로 설치하면 덮어씁니다 |

## 제거

```
bbnc self uninstall
```

`bbnc`와, 설치가 바꾼 PATH 설정만 되돌립니다. C 컴파일러는 그대로 둡니다.

모든 명령과 옵션: [명령 참조](https://github.com/LN04-kor/bibian/blob/dev/docs/reference/cli.md)

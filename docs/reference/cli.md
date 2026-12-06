# bbnc 명령 참조

`bbnc`는 bibian 컴파일러다. `.bbn` 파일을 C로 바꾸고 C 컴파일러로 컴파일한다. 모든 출력은 영어다. 같은 내용을 `bbnc help <명령>`으로 볼 수 있다.

```
bbnc <명령> [인자]
```

## 프로그램

### run

```
bbnc run <file.bbn> [args...]
```

컴파일하고 바로 실행한다. 파일 뒤의 인자는 모두 프로그램에 넘긴다. 종료 코드는 프로그램의 것이다. 임시 폴더를 쓰므로 아무것도 남지 않는다.

```
bbnc run hello.bbn
bbnc run wordcount.bbn input.txt
```

### build

```
bbnc build <file.bbn> [-o <out>]
```

실행 파일을 만든다. `-o`가 없으면 파일 이름을 따른다(`hello.bbn` → `hello`, Windows는 `hello.exe`). 현재 폴더에 만든다.

### check

```
bbnc check <file.bbn>
```

오류와 경고만 출력하고 아무것도 만들지 않는다. 오류가 없으면 종료 코드 0이다. 오류 코드의 뜻은 [errors.md](errors.md)에 있다.

### copies

```
bbnc copies <file.bbn>
```

파일 안의 모든 깊은 복사(`=`로 str, 배열, 그것을 가진 구조체를 복사)와 이동(`<-`, 지역 변수 반환)의 위치를 출력한다.

```
hello.bbn:5:17: copy 'a' (Student)
hello.bbn:8:12: move 'a'
```

## 설치와 환경

### self

```
bbnc self install [-y] [--prefix <dir>] [--no-modify-path]
bbnc self uninstall [-y] [--prefix <dir>]
```

`self install`은 다음 순서로 진행한다.
1. C 컴파일러를 확인한다. 없으면 설치를 제안한다(`doctor --fix`와 같은 절차).
2. 지금 실행한 bbnc를 `<dir>/bin`에 복사한다.
3. 복사한 bbnc로 `doctor`를 실행해 동작을 확인한다.
4. 그 폴더를 사용자 PATH에 넣는다.

같은 명령을 새 bbnc로 다시 실행하면 업데이트가 된다.

`self uninstall`은 bbnc를 지운다. 설치가 바꾼 PATH와 설정 중에서 설치 기록(`<dir>/bin/.bibian-install`)에 적힌 것만 되돌린다. 사용자가 직접 넣은 설정은 건드리지 않는다.

| 옵션 | 뜻 |
|---|---|
| `-y` | 모든 질문에 "예". 터미널이 아닌 곳(CI, 스크립트)에서는 이 옵션이 있어야 한다. 없으면 묻지 않고 실패한다 |
| `--prefix <dir>` | `<dir>/bin`에 설치한다. 기본: Linux/macOS `~/.local`, Windows `%LOCALAPPDATA%\Programs\bibian` |
| `--no-modify-path` | PATH와 셸 설정 파일을 건드리지 않고, 무엇을 추가하면 되는지만 출력한다 (install만) |

PATH 설정은 OS마다 다르다.

| OS | PATH | C 컴파일러 |
|---|---|---|
| Linux | `~/.bashrc`, `~/.bash_profile`, `~/.zshrc` 중 있는 것과 `~/.profile`에 `# >>> bibian >>>` 블록을 추가한다. fish를 쓰면 `~/.config/fish/conf.d/bibian.fish`를 만든다 | `cc`, `gcc`, `clang` 순서로 찾는다. 없으면 apt, dnf, pacman, zypper, apk 중 있는 것으로 설치를 제안한다(root가 아니면 sudo, sudo가 없으면 명령만 안내) |
| macOS | 같은 방식이며, 기본 파일은 `~/.zshrc`다. 내려받은 파일의 격리 속성도 지운다 | Xcode 명령줄 도구(`xcode-select --install`) |
| Windows | 사용자 환경 변수 `Path`(레지스트리)에 추가한다 | MSYS2 UCRT64 gcc(`C:\msys64\ucrt64\bin\gcc.exe`, MSYS2_ROOT 반영). 없으면 winget으로 MSYS2를, pacman으로 gcc를 설치한다. 찾은 gcc는 사용자 `BBN_CC`로 설정한다 |

Windows에서는 `bbnc.exe`를 탐색기에서 더블클릭해도 된다. 설치할지 묻고, 끝나면 Enter를 누를 때까지 창을 열어 둔다.

### doctor

```
bbnc doctor [--fix] [-y]
```

작은 프로그램을 컴파일해 실행해 보고, C 컴파일러가 동작하는지 알려 준다. `--fix`를 붙이면 컴파일러가 없을 때 위 표의 설치 계획을 보여 주고, 한 번 물은 뒤 실행한다. `-y`를 주면 묻지 않는다.

### version, help

```
bbnc version
bbnc help [명령]
bbnc help dev
```

`help dev`는 컴파일러 개발용 명령(`emit-c`, `dump`)과 환경 변수, 종료 코드를 보여 준다.

## 컴파일러 개발용

### emit-c

```
bbnc emit-c <file.bbn>
```

만들어진 C를 표준 출력에 쓴다. `bbnc dump <tokens|ast|resolve|types|ir> <file>`은 컴파일러의 단계 하나를 출력한다.

## 환경 변수

| 이름 | 뜻 |
|---|---|
| `BBN_CC` | 쓸 C 컴파일러의 이름이나 전체 경로. 기본: `cc`, Windows `gcc` |
| `BBN_CFLAGS` | C 컴파일러에 줄 추가 옵션. 기본 `-std=c11 -O2` 뒤에 붙는다 |
| `MSYS2_ROOT` | Windows: MSYS2가 `C:\msys64`가 아닌 곳에 있을 때 그 폴더 |

## 종료 코드 (exit code)

| 상황 | 코드 |
|---|---|
| bbnc 성공 | 0 |
| 프로그램에 오류가 있음, 설치·검사 실패 | 1 |
| 명령줄이 잘못됨 | 2 |
| 메모리 부족 | 3 |
| `run`: 프로그램의 종료 코드. `Main`이 실패하면 1, 실행 중 오류(범위 밖 접근 등)는 101 | 프로그램의 것 |

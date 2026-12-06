# bbnc 자체 설치 (self install) 설계

상태: 승인됨 (2026-12-06 18:14 KST). "(Claude 판단)"이 붙은 항목은 소유자가 정하지 않은 부분이다.

## 왜

0.0.1-alpha 배포를 실제로 설치하면서 문제가 드러났다. Windows에서는 `powershell -ExecutionPolicy Bypass -File install.ps1`이 현재 폴더 때문에 실패했다. 이를 고치려고 install.cmd를 덧붙이자 설치 경로가 셋이 됐다(sh, ps1, cmd). 소유자 판단은 "구조 자체가 복잡하다, 전용 CLI가 필요하다"였다. 고를 수 있는 방향은 둘이었고, 소유자는 사용자 쪽 설치 경험을 고르고 A안(bbnc가 스스로 설치·관리)을 택했다. 다른 방향은 개발자 쪽 출시 절차였다.

## 목표

- 사용자는 `bbnc` 실행 파일 하나만 받아 `bbnc self install`로 설치를 끝낸다. 설치 스크립트는 없다.
- OS별 차이(PATH, 셸 설정 파일, C 컴파일러 설치, macOS 격리 속성)는 bbnc 안의 C 코드가 처리한다.
- 묻지 않는 모드와 경로 지정 옵션이 있어 CI와 자동화에서도 쓸 수 있다.
- 사용자 안내 문서는 OS별 3단계 이내로 줄이고, 개발자 문서와 분리한다.

## 하지 않는 것

- `bbnc self upgrade`. 저장소가 비공개라 GitHub에서 인증 없이 받을 수 없다. 공개 전까지 업데이트는 "새 bbnc를 받아 `self install` 다시 실행"이다. (Claude 판단, 소유자에게 질문했으나 답 없음)
- 여러 버전 공존(rustup식 toolchain). 0.0.x에 과하다.
- 패키지 관리자(winget, Homebrew, scoop, apt) 배포. 공개 배포 이후의 일이다.
- 셸 자동완성 스크립트. 명령이 적어 이득이 작다.

## 대안과 선택

| 안 | 내용 | 결과 |
|---|---|---|
| A | bbnc 안에 `self install / self uninstall` | **선택** (소유자, 2026-12-06 17:37 KST) |
| B | 별도 관리 도구 `bbn` | 실행 파일 둘, 0.0.x에 과함 |
| C | 패키지 관리자 | 공개 배포 전제, 나중 단계 |

## 명령

```
bbnc self install [-y] [--prefix <dir>] [--no-modify-path]
bbnc self uninstall [-y] [--prefix <dir>]
bbnc doctor [--fix] [-y]
```

- `self`는 `help`에 한 줄로 노출한다: `self install|uninstall   install or remove bbnc for this user`.
- `-y`: 확인 질문에 모두 예. C 컴파일러 설치처럼 시스템을 바꾸는 단계도 포함한다.
- `--prefix <dir>`: 설치 위치는 `<dir>/bin/bbnc[.exe]`다. 기본값은 아래 표의 위치다.
- `--no-modify-path`: PATH와 셸 설정 파일을 건드리지 않고, 해야 할 일만 출력한다.
- `doctor --fix`: C 컴파일러가 없거나 동작하지 않으면 설치 계획을 보여 주고 한 번 확인받아 실행한다. `self install`도 내부에서 같은 단계를 호출한다.
- 종료 코드는 0 성공, 1 실패, 2 잘못된 인자다. 기존 bbnc 규칙과 같다.

## 설치 순서 (`self install`)

1. 지금 실행 중인 bbnc의 경로를 얻는다. Linux는 `/proc/self/exe`, macOS는 `_NSGetExecutablePath`, Windows는 `GetModuleFileNameW`를 쓴다.
2. C 컴파일러를 확인한다. 없으면 `doctor --fix`와 같은 절차를 밟는다. 거절하면 설치를 중단하고 무엇을 하면 되는지 출력한다.
3. 대상 폴더에 임시 이름으로 복사한다. Unix는 0755로 두고, macOS는 격리 속성을 지운다(`removexattr`의 `com.apple.quarantine`). 그다음 복사본으로 `doctor`를 실행해 동작을 확인한다.
4. 확인되면 최종 이름으로 바꾼다. 기존 파일이 있으면 덮어쓰는데, 이것이 업데이트 경로다.
5. PATH와 환경 변수를 설정한다(아래 표).
6. 결과를 출력한다. 설치 위치, 버전, "새 터미널에서 `bbnc help`", 그리고 Windows에서는 "이 창에서는 아직 PATH가 적용되지 않음"을 알린다.

이미 그 위치의 bbnc를 실행하고 있다면 복사를 생략한다. 이 경우 PATH 설정만 다시 맞추고 상태를 보고한다.

## OS별 처리

| | Linux | macOS | Windows |
|---|---|---|---|
| 기본 위치 | `~/.local/bin/bbnc` | `~/.local/bin/bbnc` | `%LOCALAPPDATA%\Programs\bibian\bin\bbnc.exe` |
| PATH | 셸 설정 파일에 표시 붙은 블록 | 같음 | `HKCU\Environment\Path`(REG_EXPAND_SZ)에 추가하고 `WM_SETTINGCHANGE` 방송 |
| 셸 설정 파일 | 있는 것 중 `~/.bashrc`, `~/.zshrc`, `~/.profile`, `~/.bash_profile`. 없으면 `~/.profile`. fish는 `~/.config/fish/conf.d/bibian.fish` | 같음. 없으면 `~/.zshrc` | 해당 없음 |
| C 컴파일러 | `cc`, `gcc`, `clang` 순으로 찾는다. 없으면 apt, dnf, pacman, zypper, apk 중 있는 것으로 명령을 보여 주고 확인 후 실행(root가 아니면 sudo). sudo가 없으면 명령만 안내한다 | `xcode-select --install`을 띄우고 "끝나면 다시 실행"을 안내한다 | `C:\msys64\ucrt64\bin\gcc.exe`(MSYS2_ROOT 반영)를 찾는다. 없으면 `winget install MSYS2.MSYS2`와 pacman으로 gcc를 설치하고, 사용자 `BBN_CC`를 설정한다 |
| 제거 | 실행 파일과 표시 블록을 지운다 | 같음 | 실행 중인 exe는 지울 수 없으므로 `bbnc.exe.old`로 이름을 바꾸고 `MoveFileEx(..., MOVEFILE_DELAY_UNTIL_REBOOT)`. PATH 항목과 설치 때 넣은 `BBN_CC`를 지운다 |

- 설치 기록은 지금 스크립트와 같은 방식으로 남긴다. `<prefix>/bin/.bibian-install`에 무엇을 추가했는지 적고, `uninstall`은 이 파일에 적힌 것만 되돌린다. 사용자가 직접 넣은 PATH나 BBN_CC는 건드리지 않는다.
- GUI 없는 서버와 sudo 없는 환경에서도 설치는 끝까지 진행된다. 컴파일러만 안내로 남는다.

### Windows 더블클릭 (Claude 제안, 소유자 동의 2026-12-06 17:41 KST: "exe로 묶는게 가장 편할 거 같아")

탐색기에서 `bbnc.exe`를 더블클릭하면 콘솔이 하나 열리고, 인자가 없으므로 도움말만 찍고 바로 닫힌다. 이를 바꾸려는 것이다. 인자가 없고 이 콘솔을 쓰는 프로세스가 자기 하나뿐이면(`GetConsoleProcessList() == 1`, 즉 탐색기에서 실행됨) 이렇게 동작한다.

```
bibian 0.0.1-alpha.3 을 이 사용자에게 설치할까요? [Y/n]
```

질문하고, 설치한 뒤 "아무 키나 누르면 닫힙니다"로 멈춘다. 이렇게 하면 Windows 안내가 "bbnc.exe 더블클릭" 한 줄이 된다. 장점은 실행 정책과 현재 폴더 문제가 없다는 것이다. 단점은 실행 파일이 실행된 방식에 따라 다르게 동작한다는 것이다. 다만 터미널에서 실행하면 그대로이고 탐색기 실행에서만 달라진다.

## 배포 폴더

```
README.md
bin/linux-x64/bbnc
bin/macos-arm64/bbnc
bin/windows-x64/bbnc.exe
examples/
```

install.sh, install.ps1, install.cmd를 지운다. `tools/dev.sh install`과 `tools/dev.ps1 install`은 빌드한 bbnc로 `self install`을 호출하게 바꾼다.

## 안내 문서

- `packaging/README.md`(release 브랜치의 README): 사용자 전용이다. 목차는 "설치(OS별 3단계 이내) → 첫 프로그램 → 자주 쓰는 명령 → 문제 해결(doctor 출력 읽는 법, PATH가 안 잡힐 때, 제거)"이다. 개발 용어(프리셋, 골든 등)는 넣지 않는다.
- 루트 `README.md`: 개발자 전용으로 정리한다. 사용자 설치 표를 빼고 packaging/README.md로 연결한다.
- `docs/reference/cli.md`: 새로 만든다. 모든 명령, 옵션, 환경 변수(BBN_CC, BBN_CFLAGS, MSYS2_ROOT), 종료 코드를 담는 한 장짜리 참조다. `bbnc help` 출력과 내용을 맞추고, 테스트가 차이를 잡는다(Claude 판단).

## 테스트

- 골든 테스트를 둔다. `self install --prefix <tmp> --no-modify-path -y`와 `self uninstall`의 출력과 파일 결과를 확인한다.
- 셸 설정 파일 편집 테스트는 `HOME`을 임시 폴더로 바꿔 bashrc, zshrc, fish 각각에 대해 추가와 제거가 짝이 맞는지 본다.
- CI는 세 OS 모두에서 배포 폴더의 bbnc로 `self install`, 새 셸에서 `bbnc run`, `self uninstall`을 돌린다. Windows는 레지스트리 PATH를 다시 읽어 확인한다.
- 회귀 확인: 배포 폴더 밖, 다른 현재 폴더, 공백과 한글이 든 경로(`D:\내 폴더\bibian`)에서 설치한다.

## 빌더에게 남기는 것

- C 코드의 파일 분리. `src/driver/install.c`와 OS별 `install_posix.c`/`install_win.c` 정도를 생각하고 있지만 구현자가 정한다.
- 출력 문구는 영어로 통일한다 (소유자 확인 2026-12-06 18:14 KST). C 컴파일러는 동봉하지 않고 설치를 제안한다 (같은 확인). 휴대용 gcc 동봉은 공개 배포 전에 다시 검토한다.

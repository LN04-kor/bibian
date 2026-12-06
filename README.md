# bibian

예측 가능한 명시적인 비용만을, 매우 간단하고 명확한 문법으로 제시하는 언어. `.bbn` 파일을 C로 바꿔 실행하는 컴파일러 `bbnc`.

- 설계: [docs/superpowers/specs/2026-12-05-bibian-v0.1-design.md](docs/superpowers/specs/2026-12-05-bibian-v0.1-design.md)
- 구현 계획: [docs/superpowers/plans/2026-12-05-bibian-v0.1.md](docs/superpowers/plans/2026-12-05-bibian-v0.1.md)
- 거절한 기능: [docs/rejected.md](docs/rejected.md), 진단 코드 등록부(개발용): [docs/ERRORS.md](docs/ERRORS.md)
- 확인 대기 중인 제안: [docs/pending-decisions.md](docs/pending-decisions.md)
- 브랜치 규칙: [docs/BRANCHES.md](docs/BRANCHES.md)

## 현재 상태

사용자 설치와 사용법은 [packaging/README.md](packaging/README.md)(출시 때 `release` 브랜치 README가 된다)에 있다. 설치 방식의 설계: [docs/superpowers/specs/2026-12-06-cli-install-design.md](docs/superpowers/specs/2026-12-06-cli-install-design.md). 출시 절차: [docs/BRANCHES.md](docs/BRANCHES.md#출시).

개발 중에는 저장소에서 빌드한 `build/debug/bbnc`를 직접 실행한다 (`bbnc help`). 설치해서 쓰려면 `build/debug/bbnc setup`.

## 개발 환경 준비 (한 번)

환경을 스스로 판별해, 빠진 도구를 한 번 확인받고 설치한 뒤 빌드·테스트로 검증한다.

| 환경 | 명령 |
|---|---|
| Windows PowerShell | `powershell -ExecutionPolicy Bypass -File tools\dev.ps1 setup` |
| Windows MSYS2 UCRT64 터미널 | `sh tools/dev.sh setup` |
| Linux | `sh tools/dev.sh setup` |
| macOS | `sh tools/dev.sh setup` |

`setup -Check`(PowerShell) / `setup --check`는 설치 없이 검사만 한다. Windows에서는 MSYS2 UCRT64의 gcc, CMake, Ninja를 쓰고, Git은 winget으로 설치한다.

## 빌드와 테스트

```
sh tools/dev.sh build            # 또는 tools\dev.ps1 build
sh tools/dev.sh test             # 전체 테스트 (debug 프리셋)
sh tools/dev.sh test asan        # AddressSanitizer (Linux/macOS)
sh tools/dev.sh test debug -R lex   # 일부만
sh tools/dev.sh golden           # 골든 기대 출력 다시 만들기, git diff로 확인 후 커밋
```

CMake를 직접 써도 된다: `cmake --preset debug && cmake --build --preset debug && ctest --preset debug`.

## 테스트 추가

`tests/<단계>/<이름>.bbn`을 만들고 `golden`을 실행하면 기대 출력이 생긴다. 내용을 확인한 뒤 함께 커밋한다. 단계: `lex`, `parse`, `resolve`, `types`, `lower`, `errors`, `run`. `run`은 `bbnc run`으로 실행한 출력이며, `<이름>.in`은 표준 입력, `<이름>.args`는 프로그램 인자(한 줄에 하나)다. 입력 파일 없이 명령줄만 시험하려면 `<이름>.cmdline`에 인자를 한 줄씩 적는다.

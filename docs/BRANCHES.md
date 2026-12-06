# 브랜치 규칙

| 브랜치 | 역할 |
|---|---|
| `dev` | 개발 작업과 코드 리뷰의 기준 브랜치 |
| `devtest` | `dev`를 따라가며 스트레스 테스트, 구조적 결점 조사, 시간·메모리 측정을 수행 |
| `release_dev` | `dev`를 따라가는 출시 준비 브랜치 |
| `release` | 기본 브랜치. 사용자 첫 화면이자 Release의 대상 브랜치. `README.md`, `install.sh`, `install.ps1`, `LATEST`와 출시 워크플로 2개(`.github/workflows/publish.yml`, `prepare-release.yml`)만 둔다. prepare-release 워크플로만 바꾼다 |

`dev`에 push하면 CI가 빌드·테스트하고, `follow.yml`이 `devtest`와 `release_dev`를 업데이트한다. 이미 각 브랜치에 있는 커밋은 Git 병합으로 보존하며, 충돌은 워크플로에서 보고한다. `bench.yml`은 갱신된 `devtest`에서 실행한다. 결과는 [Actions](https://github.com/LN04-kor/bibian/actions)의 작업 요약과 벤치마크 산출물에서 확인한다.

## 출시

버전은 `CMakeLists.txt`의 `project(bibian VERSION x.y.z)`와 `set(BIBIAN_PRERELEASE "...")`로 정한다. 전체 버전은 `x.y.z-<표기>`(SemVer)이며, 태그는 `v` 없이 전체 버전을 쓴다. 자동화는 태그를 만들지 않는다.

출시 순서:

1. `dev`에서 `CMakeLists.txt`의 버전을 올리고 push한다 (CI 통과 확인, 가능하면 `[full-ci]`).
2. Actions → **prepare-release** → Run workflow. `release` 브랜치가 `packaging/README.md`, `packaging/install.sh`, `packaging/install.ps1`, `LATEST`(버전 한 줄)와 `dev`의 출시 워크플로 2개로 바뀐다. (GitHub는 기본 브랜치인 `release`에 있는 워크플로만 수동 실행 버튼을 보여 주고, Release 게시 이벤트도 태그 커밋의 워크플로를 읽기 때문에 워크플로 2개는 `release`에도 둔다.) 커밋 `bibian <버전>`의 `Source-Commit: <sha>`가 빌드할 `dev` 커밋이다.
3. GitHub → Releases → Draft a new release: 대상(Target) **release**, 태그는 새로 **`<전체 버전>`**(예: `0.0.1-alpha.4`, `v`·접두어 없이, 대소문자 그대로). 버전에 `-`가 있으면 "Set as a pre-release"를 켠다. Publish.
4. 게시하면 publish 워크플로가 `Source-Commit`의 소스를 Linux x64·arm64(Alpine 정적), macOS universal, Windows x64에서 테스트·빌드하고, Windows 설치기 `bibian-setup-<버전>.exe`와 `SHA256SUMS`까지 그 Release에 붙인다. 태그와 소스의 버전이 다르면 아무것도 붙이지 않고 실패한다.
5. 실패했으면 원인을 고친 뒤(워크플로를 고쳤으면 2번부터) Actions → **publish** → Run workflow에 태그를 넣어 다시 돌린다(파일은 덮어쓴다).

설치 스크립트는 `release` 브랜치의 `LATEST`로 최신 버전을 찾으므로, 2번 뒤 4번이 끝나기 전에는 설치가 잠깐 실패할 수 있다. 사용자 문서와 설치 스크립트의 원본은 `dev`의 `packaging/`이다. `release`를 직접 고치지 않는다.

## CI

`dev`에 push할 때는 Linux 작업(gcc/clang × debug/asan, bench)만 돈다. macOS와 Windows는 커밋 메시지에 `[full-ci]`를 넣었을 때만 돈다.

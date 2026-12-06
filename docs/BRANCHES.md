# 브랜치 규칙

| 브랜치 | 역할 |
|---|---|
| `dev` | 개발 작업과 코드 리뷰의 기준 브랜치 |
| `devtest` | `dev`를 따라가며 스트레스 테스트, 구조적 결점 조사, 시간·메모리 측정을 수행 |
| `release_dev` | `dev`를 따라가는 출시 준비 브랜치 |
| `release` | 사용자 첫 화면. `README.md`, `install.sh`, `install.ps1`, `LATEST` 네 파일만 둔다. 출시 워크플로만 바꾼다 |

`dev`에 push하면 CI가 빌드·테스트하고, `follow.yml`이 `devtest`와 `release_dev`를 업데이트한다. 이미 각 브랜치에 있는 커밋은 Git 병합으로 보존하며, 충돌은 워크플로에서 보고한다. `bench.yml`은 갱신된 `devtest`에서 실행한다. 결과는 [Actions](https://github.com/LN04-kor/bibian/actions)의 작업 요약과 벤치마크 산출물에서 확인한다.

## 출시

버전은 `CMakeLists.txt`의 `project(bibian VERSION x.y.z)`와 `set(BIBIAN_PRERELEASE "...")`로 정한다. 전체 버전은 `x.y.z-<표기>`(SemVer)이며, 태그는 `v` 없이 전체 버전을 쓴다. 자동화는 태그를 만들지 않는다.

소유자가 하는 일:

1. `CMakeLists.txt`의 버전을 올리고 `dev`에 push한다 (CI 통과 확인, 가능하면 `[full-ci]`).
2. 그 커밋에 태그를 달아 push한다: `git tag 0.0.1-alpha.4 && git push origin 0.0.1-alpha.4`.

태그 push로 `publish.yml`이 돈다:

- 태그와 `CMakeLists.txt` 버전이 다르면 아무것도 올리지 않고 실패한다.
- Linux x64·arm64(Alpine 정적), macOS universal, Windows x64를 각각 테스트 후 빌드하고, Windows 설치기 `bibian-setup-<버전>.exe`를 만든다.
- `SHA256SUMS`와 함께 GitHub Release에 올린다. 버전에 `-`가 있으면 사전 출시로 올린다.
- `release` 브랜치를 `packaging/README.md`, `packaging/install.sh`, `packaging/install.ps1`과 `LATEST`(버전 한 줄)로 바꿔 커밋 `bibian <버전>`을 push한다. 설치 스크립트는 `LATEST`로 최신 버전을 찾는다.

출시 사용자 문서와 설치 스크립트의 원본은 `dev`의 `packaging/`이다. `release`를 직접 고치지 않는다.

## CI

`dev`에 push할 때는 Linux 작업(gcc/clang × debug/asan, bench)만 돈다. macOS와 Windows는 커밋 메시지에 `[full-ci]`를 넣었을 때만 돈다.

# 브랜치 규칙

| 브랜치 | 역할 |
|---|---|
| `dev` | 개발 작업과 코드 리뷰의 기준 브랜치 |
| `devtest` | `dev`를 따라가며 스트레스 테스트, 구조적 결점 조사, 시간·메모리 측정을 수행 |
| `release_dev` | `dev`를 따라가는 출시 준비 브랜치 |
| `release` | 배포 전용 브랜치. 개발 흔적 없이 배포물만 담는다 (현재 비어 있음) |

`dev`에 push하면 CI가 빌드·테스트하고, `follow.yml`이 `devtest`와 `release_dev`를 업데이트한다. 이미 각 브랜치에 있는 커밋은 Git 병합으로 보존하며, 충돌은 워크플로에서 보고한다. `bench.yml`은 갱신된 `devtest`에서 실행한다. 결과는 [Actions](https://github.com/LN04-kor/bibian/actions)의 작업 요약과 벤치마크 산출물에서 확인한다.

## 출시

버전은 `CMakeLists.txt`의 `project(bibian VERSION x.y.z)`와 `set(BIBIAN_PRERELEASE "...")`로 정한다. 전체 버전은 `x.y.z-<표기>`(SemVer)이며, 태그는 `v` 없이 전체 버전을 쓴다.

배포 과정(패키징, 설치 방식, 배포 폴더 구성)은 사용자 사용 명세를 새로 잡은 뒤 다시 만든다. 그때까지 `release`에는 아무것도 배포하지 않는다.

## CI

`dev`에 push할 때는 Linux 작업(gcc/clang × debug/asan, bench)만 돈다. macOS와 Windows는 커밋 메시지에 `[full-ci]`를 넣었을 때만 돈다.

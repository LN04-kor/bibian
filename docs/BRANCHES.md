# 브랜치 규칙

| 브랜치 | 역할 |
|---|---|
| `dev` | 개발 작업과 코드 리뷰의 기준 브랜치 |
| `devtest` | `dev`를 따라가며 스트레스 테스트, 구조적 결점 조사, 시간·메모리 측정을 수행 |
| `release_dev` | `dev`를 따라가는 출시 준비 브랜치. 검증할 패키지의 소스 커밋을 여기서 선택 |
| `release` | 사용자가 내려받는 기본 브랜치. 설치 안내, 설치 스크립트, 플랫폼별 실행 파일, 예제를 배포 |

`dev`에 push하면 CI가 빌드·테스트하고, `follow.yml`이 `devtest`와 `release_dev`를 업데이트한다. 이미 각 브랜치에 있는 커밋은 Git 병합으로 보존하며, 충돌은 워크플로에서 보고한다. `bench.yml`은 갱신된 `devtest`에서 실행한다. 결과는 [Actions](https://github.com/LN04-kor/bibian/actions)의 작업 요약과 벤치마크 산출물에서 확인한다.

## 새 버전 출시

버전은 `CMakeLists.txt`의 두 줄로 정한다: `project(bibian VERSION x.y.z)`와 `set(BIBIAN_PRERELEASE "...")`. 사전 출시 표기가 있으면 전체 버전은 `x.y.z-<표기>`(SemVer)이고, 비우면 정식 `x.y.z`다. `bbnc version`, 패키지 이름, 배포 커밋, 태그가 모두 이 전체 버전을 쓴다.

예: `0.0.1-alpha.1` → `0.0.1-alpha.2` → … → 정식 `0.0.1`(표기를 비움). SemVer에서 `0.0.1-alpha.N`은 `0.0.1`보다 앞선 버전이다.

1. `dev`에서 버전이나 사전 출시 표기를 올려 push한다.
2. `follow.yml`이 `release_dev`를 갱신한 뒤 `release.yml`을 호출한다. `release`에 아직 `bibian <전체 버전>` 배포 커밋이 없으면, 그 `release_dev` 커밋으로 Linux x64, macOS arm64, Windows x64 배포본을 만든다. 세 플랫폼에서 빌드, 테스트, 설치, 예제 실행을 통과하면 배포 파일만 담은 커밋을 `release`에 올린다. 커밋 본문의 `Source-Commit`에 원본 커밋을 기록한다.
3. 같은 버전으로 다시 push하면 이미 배포된 버전이므로 건너뛴다.
4. 태그와 GitHub Release는 워크플로가 만들지 않는다. 소유자가 배포 커밋에 `v` 없이 전체 버전으로 태그를 단다.

   ```sh
   git fetch origin release
   git tag 0.0.1-alpha.1 FETCH_HEAD
   git push origin 0.0.1-alpha.1
   ```

   GitHub Releases에서 그 태그로 릴리스를 만들면 자동 첨부되는 소스 ZIP이 곧 배포 폴더다. 사전 출시 버전은 pre-release로 표시한다.

## 배포 폴더

```text
README.md
bin/linux-x64/bbnc
bin/macos-arm64/bbnc
bin/windows-x64/bbnc.exe
examples/
```

`bbnc self install`(Windows는 `bbnc.exe` 더블클릭)이 사용자 PATH를 설정하고 `bbnc doctor`로 실행을 확인한다. Windows에서는 필요할 때 사용자 `BBN_CC`도 설정한다.

## CI 비용

비공개 저장소의 GitHub Actions 무료 한도는 월 $12어치다. macOS는 분당 단가가 Linux의 약 10배, Windows는 약 1.7배다. 그래서 `dev`에 push할 때는 Linux 작업(gcc/clang × debug/asan, bench)만 돈다. macOS와 Windows는 다음 두 경우에만 돈다.

- 커밋 메시지에 `[full-ci]`를 넣었을 때
- 버전을 올려 `release.yml`이 세 OS 패키지를 만들 때. 이때 빌드, 테스트, 설치 확인을 모두 한다.

한도를 넘으면 macOS와 Windows 작업이 시작되지 않는다. 한도는 결제 주기가 시작될 때 초기화된다.

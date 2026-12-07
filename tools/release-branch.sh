#!/usr/bin/env sh
# release 브랜치를 지금 커밋(dev)의 사용자용 파일로 바꿔 push한다.
#   sh tools/release-branch.sh            (prepare-release 워크플로가 부른다)
# release에는 README.md, install.sh, install.ps1, LATEST, docs/(사용자 문서 3개)와 출시 워크플로 2개(publish, prepare-release)만 둔다.
# 워크플로가 release에 있어야 하는 이유: GitHub는 기본 브랜치(release)의 워크플로만 Actions에서 수동 실행하게 하고,
# Release 게시 이벤트는 태그 커밋(release)의 워크플로를 읽는다 (결정 2026-12-06 22:51 KST).
# 커밋 메시지: 'bibian <버전>' + 'Source-Commit: <이 커밋>' (publish가 이 소스로 빌드한다).
# 커밋 작성자는 GIT_AUTHOR_*/GIT_COMMITTER_* 또는 git 설정을 따른다.
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT"
[ -z "$(git status --porcelain)" ] || { echo "error: working tree has changes; commit them first"; exit 1; }

base=$(sed -n 's/^project(bibian VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
pre=$(sed -n 's/^ *set(BIBIAN_PRERELEASE "\([^"]*\)").*/\1/p' CMakeLists.txt | head -1)
version=$base
[ -n "$pre" ] && version="$base-$pre"
src=$(git rev-parse HEAD)

git fetch -q origin release
wt=$(mktemp -d)
trap 'git worktree remove --force "$wt" >/dev/null 2>&1 || true; rm -rf "$wt"' EXIT INT TERM
git worktree add -q --detach "$wt" FETCH_HEAD
(
  cd "$wt"
  git rm -rq --ignore-unmatch .
  cp "$ROOT/packaging/README.md" README.md
  cp "$ROOT/packaging/install.sh" install.sh
  cp "$ROOT/packaging/install.ps1" install.ps1
  mkdir -p docs
  cp "$ROOT"/packaging/docs/*.md docs/
  echo "$version" >LATEST
  mkdir -p .github/workflows
  cp "$ROOT/.github/workflows/publish.yml" .github/workflows/publish.yml
  cp "$ROOT/.github/workflows/prepare-release.yml" .github/workflows/prepare-release.yml
  git add README.md install.sh install.ps1 LATEST docs .github/workflows
  # 파일이 같아도 소스가 바뀌었으면 커밋한다 (publish가 Source-Commit으로 빌드하므로)
  git commit -q --allow-empty -m "bibian $version" -m "Source-Commit: $src"
  git push -q origin HEAD:release
  echo "release branch: bibian $version (Source-Commit: $src)"
)

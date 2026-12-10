#!/bin/sh
# bibian 설치 스크립트 (Linux, macOS)
#
#   curl -fsSL https://raw.githubusercontent.com/LN04-kor/bibian/release/install.sh | sh
#   curl -fsSL https://raw.githubusercontent.com/LN04-kor/bibian/release/install.sh | sh -s -- -y
#
# 하는 일: 이 OS용 bbnc를 받아 SHA256SUMS로 확인하고 <prefix>/bin/bbnc에 둔 뒤
# 'bbnc setup'에 나머지(PATH, C 컴파일러 확인, 동작 확인)를 맡긴다.
#
# 환경 변수
#   BIBIAN_PREFIX      설치 폴더 (기본 ~/.local → ~/.local/bin/bbnc)
#   BIBIAN_VERSION     설치할 버전 (기본: 최신)
#   BIBIAN_BASE_URL    릴리스 파일 주소 (기본 GitHub Releases)
#   BIBIAN_LATEST_URL  최신 버전 번호 파일 주소
# 인자
#   -y                 묻지 않고 진행 (C 컴파일러 설치 포함)
#   --managed          버전별 저장소에 설치 (PATH와 C 컴파일러 설정 생략)
set -eu

repo_raw="https://raw.githubusercontent.com/LN04-kor/bibian/release"
base_url=${BIBIAN_BASE_URL:-https://github.com/LN04-kor/bibian/releases/download}
latest_url=${BIBIAN_LATEST_URL:-$repo_raw/LATEST}
prefix=${BIBIAN_PREFIX:-$HOME/.local}

yes=0
managed=0
for a in "$@"; do
  case "$a" in
    -y|--yes) yes=1 ;;
    --managed) managed=1 ;;
    *) echo "error: unknown option '$a' (use -y or --managed)" >&2; exit 2 ;;
  esac
done

say() { printf '%s\n' "$*"; }
die() { printf 'error: %s\n' "$*" >&2; exit 1; }

case "$(uname -s)" in
  Linux)
    case "$(uname -m)" in
      x86_64|amd64) asset=bbnc-linux-x64 ;;
      aarch64|arm64) asset=bbnc-linux-arm64 ;;
      *) say "bibian has no build for Linux $(uname -m)."
         say "supported: Linux x86_64, Linux aarch64, macOS 11+ (Intel and Apple silicon), Windows x64/ARM64"
         exit 1 ;;
    esac ;;
  Darwin) asset=bbnc-macos-universal ;;
  *) say "bibian has no build for $(uname -s)."
     say "supported: Linux x86_64, Linux aarch64, macOS 11+ (Intel and Apple silicon), Windows x64/ARM64"
     say "on Windows, use the installer (bibian-setup-<version>.exe) or install.ps1 instead."
     exit 1 ;;
esac

if command -v curl >/dev/null 2>&1; then
  fetch() { curl -fsSL "$1" -o "$2"; }
elif command -v wget >/dev/null 2>&1; then
  fetch() { wget -q "$1" -O "$2"; }
else
  die "need curl or wget to download bibian"
fi

if command -v sha256sum >/dev/null 2>&1; then
  sha256() { sha256sum "$1" | cut -d' ' -f1; }
elif command -v shasum >/dev/null 2>&1; then
  sha256() { shasum -a 256 "$1" | cut -d' ' -f1; }
else
  die "need sha256sum or shasum to check the download"
fi

tmp=$(mktemp -d 2>/dev/null || mktemp -d -t bibian)
staged=
cleanup() {
  rm -rf "$tmp"
  if [ -n "$staged" ]; then rm -f "$staged"; fi
}
trap cleanup EXIT
trap 'exit 1' INT TERM

version=${BIBIAN_VERSION:-}
if [ -z "$version" ]; then
  fetch "$latest_url" "$tmp/LATEST" || die "cannot read the latest version from $latest_url"
  version=$(tr -d ' \r\n' <"$tmp/LATEST")
  [ -n "$version" ] || die "the latest version file is empty ($latest_url)"
fi

if [ "$managed" -eq 1 ]; then
  case "$version" in
    ''|[!0-9]*|*[!0-9A-Za-z.-]*|*.) die "invalid managed version '$version'" ;;
  esac
  prefix="$prefix/versions/$version"
fi

say "downloading bibian $version ($asset)"
fetch "$base_url/$version/$asset" "$tmp/bbnc" || die "cannot download $base_url/$version/$asset (is '$version' a released version?)"
fetch "$base_url/$version/SHA256SUMS" "$tmp/SHA256SUMS" || die "cannot download $base_url/$version/SHA256SUMS"

want=$(awk -v f="$asset" '$2 == f || $2 == "*" f { print $1 }' "$tmp/SHA256SUMS")
[ -n "$want" ] || die "SHA256SUMS has no checksum for $asset"
got=$(sha256 "$tmp/bbnc")
[ "$want" = "$got" ] || die "checksum mismatch for $asset (download damaged or tampered); nothing was installed"

mkdir -p "$prefix/bin" || die "cannot create $prefix/bin"
if [ "$managed" -eq 1 ]; then
  [ ! -d "$prefix/bin/bbnc" ] || die "cannot write $prefix/bin/bbnc"
  staged=$(mktemp "$prefix/bin/.bbnc.XXXXXX") || die "cannot stage the managed executable"
  cp "$tmp/bbnc" "$staged" && chmod +x "$staged" &&
    mv -f "$staged" "$prefix/bin/bbnc" || die "cannot write $prefix/bin/bbnc"
  say "installed $prefix/bin/bbnc"
  exit 0
fi
chmod +x "$tmp/bbnc"
mv -f "$tmp/bbnc" "$prefix/bin/bbnc" || die "cannot write $prefix/bin/bbnc"
say "installed $prefix/bin/bbnc"

# exec 하면 EXIT trap이 돌지 않으므로 임시 폴더를 먼저 지운다
rm -rf "$tmp"
trap - EXIT INT TERM
if [ $yes -eq 1 ]; then
  exec "$prefix/bin/bbnc" setup -y --prefix "$prefix"
fi
# curl | sh 에서는 표준 입력이 이 스크립트라서 질문은 터미널(/dev/tty)로 받는다.
if (exec </dev/tty) 2>/dev/null; then
  exec "$prefix/bin/bbnc" setup --prefix "$prefix" </dev/tty
fi
say "no terminal to ask questions; finish the setup with:"
say "  curl -fsSL $repo_raw/install.sh | sh -s -- -y"
say "or run: \"$prefix/bin/bbnc\" setup -y --prefix \"$prefix\""
exit 1

#!/usr/bin/env sh
# 배포용 bbnc 실행 파일 하나 만들기 (이 OS, 이 CPU용). publish.yml이 OS마다 부른다.
#
#   sh tools/dist.sh <출력 폴더>   →   <출력 폴더>/bbnc-<os>-<cpu>[.exe]
#
#   Linux:   정적 링크. Alpine(musl) 안에서 실행하는 것을 전제로 한다 (glibc 정적 링크는 쓰지 않는다).
#            → bbnc-linux-x64, bbnc-linux-arm64
#   macOS:   arm64 + x86_64 universal, macOS 11 이상, ad-hoc 서명 → bbnc-macos-universal
#   Windows: MSYS2 UCRT64 터미널에서. 정적 링크 → bbnc-windows-x64.exe
# 테스트를 같은 설정으로 돌린 뒤 복사한다. 종료 코드: 0 성공, 1 실패, 2 잘못된 인자
set -eu
[ $# -eq 1 ] || { echo "usage: sh tools/dist.sh <out-dir>"; exit 2; }
ROOT=$(cd "$(dirname "$0")/.." && pwd)
OUT=$1
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)

case "$(uname -s)" in
  Linux) os=linux ;;
  Darwin) os=macos ;;
  MINGW*|MSYS*) os=windows ;;
  *) echo "unsupported OS: $(uname -s)"; exit 1 ;;
esac
case "$(uname -m)" in
  x86_64|amd64) cpu=x64 ;;
  aarch64|arm64) cpu=arm64 ;;
  *) echo "unsupported CPU: $(uname -m)"; exit 1 ;;
esac

BUILD="$ROOT/build/dist"
rm -rf "$BUILD"
exe=bbnc
case "$os" in
  linux)
    if [ ! -e /etc/alpine-release ]; then
      echo "build the Linux release inside Alpine (musl), e.g.:"
      echo "  docker run --rm -v \"\$PWD\":/w -w /w alpine:3.20 sh -c 'apk add build-base cmake ninja curl && sh tools/dist.sh out'"
      exit 1
    fi
    set -- -DCMAKE_EXE_LINKER_FLAGS=-static ;;
  windows)
    exe=bbnc.exe
    set -- -DCMAKE_EXE_LINKER_FLAGS=-static ;;
  macos)
    cpu=universal
    set -- "-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64" -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0 ;;
esac

cmake -S "$ROOT" -B "$BUILD" -G Ninja -DCMAKE_BUILD_TYPE=Release "$@" >/dev/null
cmake --build "$BUILD"
ctest --test-dir "$BUILD" --output-on-failure -j 8 >"$BUILD/ctest.log" 2>&1 || { tail -40 "$BUILD/ctest.log"; exit 1; }
tail -1 "$BUILD/ctest.log"

suffix=""
[ "$os" = windows ] && suffix=.exe
target="$OUT/bbnc-$os-$cpu$suffix"
cp "$BUILD/$exe" "$target"
case "$os" in
  macos)
    strip -x "$target"
    codesign --force --sign - "$target" ;;
  *) strip "$target" ;;
esac
"$target" version
echo "built: $target"

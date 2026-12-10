#!/usr/bin/env sh
# packaging/install.sh 시험: 로컬 폴더를 릴리스처럼 꾸며 file:// 로 설치한다.
#   sh install_sh_test.sh <install.sh> <bbnc> <작업 폴더>
set -u
INSTALL_SH=$1
BBNC=$2
WORK=$3
# file:// 주소는 curl만 읽는다 (busybox wget은 못 읽는다)
command -v curl >/dev/null 2>&1 || { echo "skip: curl is needed to test file:// downloads"; exit 0; }
rm -rf "$WORK"
mkdir -p "$WORK/rel/0.0.0-test" "$WORK/home"
fail=0
bad() { echo "FAIL: $*"; fail=1; }

case "$(uname -s)" in
  Linux) case "$(uname -m)" in aarch64|arm64) asset=bbnc-linux-arm64 ;; *) asset=bbnc-linux-x64 ;; esac ;;
  Darwin) asset=bbnc-macos-universal ;;
  *) echo "skip: unsupported test OS"; exit 0 ;;
esac
cp "$BBNC" "$WORK/rel/0.0.0-test/$asset"
echo "0.0.0-test" >"$WORK/LATEST"
if command -v sha256sum >/dev/null 2>&1; then
  sum=$(sha256sum "$WORK/rel/0.0.0-test/$asset" | cut -d' ' -f1)
else
  sum=$(shasum -a 256 "$WORK/rel/0.0.0-test/$asset" | cut -d' ' -f1)
fi
printf '%s  %s\n' "$sum" "$asset" >"$WORK/rel/0.0.0-test/SHA256SUMS"

export HOME="$WORK/home"
export BIBIAN_BASE_URL="file://$WORK/rel"
export BIBIAN_LATEST_URL="file://$WORK/LATEST"
export BIBIAN_PREFIX="$WORK/prefix"
unset BIBIAN_VERSION

# 1. 정상 설치 (-y, 터미널 없음)
out=$(sh "$INSTALL_SH" -y </dev/null 2>&1); rc=$?
[ $rc -eq 0 ] || bad "install rc=$rc: $out"
v=$("$BIBIAN_PREFIX/bin/bbnc" version 2>&1) || bad "installed bbnc version failed: $v"
echo "$out" | grep -q "test program: ok" || bad "setup did not run doctor: $out"

# 2. -y 없이, 터미널 없음 → 안내하고 종료 1 (터미널이 있으면 질문을 기다리므로 시험하지 않는다)
rm -rf "$BIBIAN_PREFIX"
if ! (exec </dev/tty) 2>/dev/null; then
  out=$(sh "$INSTALL_SH" </dev/null 2>&1); rc=$?
  [ $rc -eq 1 ] || bad "no tty rc=$rc (want 1): $out"
  echo "$out" | grep -q "sh -s -- -y" || bad "no rerun hint: $out"
fi

# 3. 해시 불일치 → 종료 1, checksum
rm -rf "$BIBIAN_PREFIX"
printf '%s  %s\n' "0000000000000000000000000000000000000000000000000000000000000000" "$asset" >"$WORK/rel/0.0.0-test/SHA256SUMS"
out=$(sh "$INSTALL_SH" -y </dev/null 2>&1); rc=$?
[ $rc -eq 1 ] || bad "bad hash rc=$rc (want 1): $out"
echo "$out" | grep -q "checksum" || bad "no checksum message: $out"
[ ! -e "$BIBIAN_PREFIX/bin/bbnc" ] || bad "bbnc installed despite bad checksum"

# 4. BIBIAN_VERSION 지정 + 없는 버전 → 종료 1
export BIBIAN_VERSION=9.9.9
out=$(sh "$INSTALL_SH" -y </dev/null 2>&1); rc=$?
[ $rc -eq 1 ] || bad "missing version rc=$rc (want 1): $out"

# Managed installation: two version directories, no setup, bad update preserves the old copy.
export BIBIAN_PREFIX="$WORK/managed prefix"
for BIBIAN_VERSION in 0.0.0-test 0.0.1-test; do
  dir="$WORK/rel/$BIBIAN_VERSION"
  mkdir -p "$dir"
  cp "$BBNC" "$dir/$asset"
  printf '%s  %s\n' "$sum" "$asset" >"$dir/SHA256SUMS"
  out=$(sh "$INSTALL_SH" --managed </dev/null 2>&1); rc=$?
  [ "$rc" -eq 0 ] || bad "managed install rc=$rc: $out"
  cmp "$BBNC" "$BIBIAN_PREFIX/versions/$BIBIAN_VERSION/bin/bbnc" || bad "managed binary mismatch"
done
[ ! -e "$BIBIAN_PREFIX/bin/bbnc" ] || bad "managed install overwrote the default bbnc"
listed=$("$BBNC" toolchain list)
expected=$(printf '0.0.0-test\n0.0.1-test')
[ "$listed" = "$expected" ] || bad "managed list: $listed"
BIBIAN_VERSION=0.0.1-test
printf '%064d  %s\n' 0 "$asset" >"$WORK/rel/$BIBIAN_VERSION/SHA256SUMS"
out=$(sh "$INSTALL_SH" --managed </dev/null 2>&1); rc=$?
[ "$rc" -eq 1 ] || bad "managed bad hash rc=$rc: $out"
cmp "$BBNC" "$BIBIAN_PREFIX/versions/$BIBIAN_VERSION/bin/bbnc" || bad "bad checksum replaced managed binary"
BIBIAN_VERSION=../escape
out=$(sh "$INSTALL_SH" --managed </dev/null 2>&1); rc=$?
if [ "$rc" -ne 1 ] || ! echo "$out" | grep -q 'invalid managed version'; then
  bad "accepted invalid version: $out"
fi

[ $fail -eq 0 ] && echo "install.sh: all checks passed"
exit $fail

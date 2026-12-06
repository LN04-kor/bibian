#!/usr/bin/env sh
# bibian 개발 도구 (Linux, macOS, Windows MSYS2 UCRT64 터미널)
# Windows PowerShell에서는 tools/dev.ps1 을 쓴다.
#
#   sh tools/dev.sh env                 판별한 환경 출력
#   sh tools/dev.sh setup [옵션]         도구 검사 → 빠진 것을 한 번 확인받고 설치 → 빌드·테스트로 검증
#        --check      검사만 (설치하지 않음)
#        --yes        확인 없이 설치
#        --no-verify  설치 뒤 빌드·테스트 검증 생략
#   sh tools/dev.sh build  [프리셋]      구성 + 빌드 (기본 프리셋: debug)
#   sh tools/dev.sh test   [프리셋] [ctest 인자...]   빌드 후 테스트 (예: test debug -R lex)
#   sh tools/dev.sh golden [프리셋]      골든 기대 출력 다시 만들기 (git diff로 확인 후 커밋)
#   sh tools/dev.sh clean                build/ 지우기
#   sh tools/dev.sh install [폴더]       release로 빌드해 bbnc self install (기본 폴더: ~/.local → ~/.local/bin/bbnc)
#   sh tools/dev.sh uninstall [폴더]     bbnc self uninstall
#   sh tools/dev.sh package              배포 묶음 dist/bibian-<버전>-<os>-<cpu>.tar.gz (이 OS용 bbnc만)
#
# 필요한 도구: C 컴파일러(gcc 또는 clang), CMake 3.21+, Ninja, Git, Node.js 18+와 npm(VS Code 확장)
# 종료 코드: 0 성공, 1 실패 또는 빠진 도구, 2 잘못된 인자

set -u
ROOT=$(cd "$(dirname "$0")/.." && pwd)
SELF="$ROOT/tools/dev.sh"

have() { command -v "$1" >/dev/null 2>&1; }
die() { echo "$*"; exit 1; }

# ---------- 환경 판별 ----------
# ENV: linux | macos | ucrt64
detect_env() {
  case "$(uname -s)" in
    Linux) ENV=linux ;;
    Darwin) ENV=macos ;;
    MINGW*|MSYS*|CYGWIN*)
      case "${MSYSTEM:-}" in
        UCRT64) ENV=ucrt64 ;;
        *)
          echo "이 터미널(${MSYSTEM:-알 수 없음})은 지원하지 않습니다."
          echo "  - MSYS2라면 시작 메뉴의 'MSYS2 UCRT64' 터미널에서 다시 실행하세요."
          echo "  - Git Bash나 다른 환경이라면 PowerShell에서 'powershell -ExecutionPolicy Bypass -File tools\\dev.ps1 setup'을 쓰세요."
          exit 1 ;;
      esac ;;
    *) die "지원하지 않는 운영체제: $(uname -s)" ;;
  esac

  PM=""
  case "$ENV" in
    macos) have brew && PM=brew ;;
    ucrt64) PM=ucrt64 ;;
    linux)
      if have apt-get; then PM=apt
      elif have dnf; then PM=dnf
      elif have pacman; then PM=pacman
      elif have zypper; then PM=zypper
      fi ;;
  esac
}

# 3.22.1 >= 3.21 ?
ver_ge() {
  [ "$(printf '%s\n%s\n' "$2" "$1" | sort -t. -k1,1n -k2,2n -k3,3n | head -n1)" = "$2" ]
}

# 도구 → 패키지 이름
pkg_for() {
  case "$PM:$1" in
    ucrt64:cc) echo mingw-w64-ucrt-x86_64-gcc ;;
    ucrt64:clang) echo mingw-w64-ucrt-x86_64-clang ;;
    ucrt64:cmake) echo mingw-w64-ucrt-x86_64-cmake ;;
    ucrt64:ninja) echo mingw-w64-ucrt-x86_64-ninja ;;
    ucrt64:git) echo git ;;
    ucrt64:node) echo mingw-w64-ucrt-x86_64-nodejs ;;
    apt:cc) echo build-essential ;;
    brew:cc) echo "" ;;
    *:cc) echo gcc ;;
    *:clang) echo clang ;;
    *:cmake) echo cmake ;;
    apt:ninja|dnf:ninja) echo ninja-build ;;
    *:ninja) echo ninja ;;
    *:git) echo git ;;
    brew:node) echo node ;;
    *:node) echo "nodejs npm" ;;
  esac
}

report() { printf '  [%s] %s\n' "$1" "$2"; }

check_tools() {
  MISSING=""
  if have gcc || have clang; then
    report "있음" "C 컴파일러: $( (have gcc && gcc --version || clang --version) 2>/dev/null | head -n1)"
  else
    report "없음" "C 컴파일러 (gcc 또는 clang)"; MISSING="$MISSING cc"
  fi
  if have clang; then report "있음" "clang (선택)"; else report "선택" "clang 없음: clang으로도 빌드해 보려면 'setup --with-clang'"; fi
  if have cmake; then
    v=$(cmake --version | head -n1 | sed 's/[^0-9]*\([0-9][0-9.]*\).*/\1/')
    if ver_ge "$v" 3.21; then report "있음" "CMake $v"
    else report "낡음" "CMake $v (3.21 이상 필요)"; MISSING="$MISSING cmake"; fi
  else report "없음" "CMake 3.21 이상"; MISSING="$MISSING cmake"; fi
  if have ninja; then report "있음" "Ninja $(ninja --version)"; else report "없음" "Ninja"; MISSING="$MISSING ninja"; fi
  if have git; then report "있음" "$(git --version)"; else report "없음" "Git"; MISSING="$MISSING git"; fi
  if have node && have npm; then
    v=$(node --version | sed 's/^v//')
    if ver_ge "$v" 18; then report "있음" "Node.js $v, npm $(npm --version)"
    else report "낡음" "Node.js $v (18 이상 필요)"; MISSING="$MISSING node"; fi
  else report "없음" "Node.js 18 이상과 npm (VS Code 확장)"; MISSING="$MISSING node"; fi
  if [ "${WITH_CLANG:-0}" = 1 ] && ! have clang; then MISSING="$MISSING clang"; fi
}

cmd_setup() {
  CHECK=0; YES=0; VERIFY=1; WITH_CLANG=0
  for a in "$@"; do
    case "$a" in
      --check) CHECK=1 ;; --yes|-y) YES=1 ;; --no-verify) VERIFY=0 ;; --with-clang) WITH_CLANG=1 ;;
      *) echo "알 수 없는 인자: $a"; exit 2 ;;
    esac
  done
  echo "bibian 개발 환경 검사 (환경: $ENV)"
  check_tools
  if [ -n "$MISSING" ]; then
    [ "$CHECK" = 1 ] && die "빠진 도구:$MISSING"
    if [ "$ENV" = macos ] && echo "$MISSING" | grep -q ' cc'; then
      have xcode-select && xcode-select --install 2>/dev/null
      die "C 컴파일러는 Xcode 명령줄 도구로 설치합니다. 설치 창이 끝난 뒤 다시 실행하세요."
    fi
    [ -n "$PM" ] || die "지원하는 패키지 관리자(apt, dnf, pacman, zypper, brew)가 없습니다. 위 도구를 직접 설치하세요."
    PKGS=""
    for t in $MISSING; do PKGS="$PKGS $(pkg_for "$t")"; done
    SUDO=""
    case "$PM" in apt|dnf|pacman|zypper) [ "$(id -u)" != 0 ] && SUDO=sudo ;; esac
    case "$PM" in
      apt) CMD="$SUDO apt-get update && $SUDO apt-get install -y$PKGS" ;;
      dnf) CMD="$SUDO dnf install -y$PKGS" ;;
      pacman|ucrt64) CMD="$SUDO pacman -S --needed --noconfirm$PKGS" ;;
      zypper) CMD="$SUDO zypper install -y$PKGS" ;;
      brew) CMD="brew install$PKGS" ;;
    esac
    echo "설치 명령: $CMD"
    if [ "$YES" != 1 ]; then
      printf "이대로 설치할까요? [y/N] "; read -r ans
      case "$ans" in y|Y) ;; *) die "설치하지 않았습니다." ;; esac
    fi
    sh -c "$CMD" || die "설치가 실패했습니다."
    echo "설치를 마쳤습니다. 다시 검사합니다."
    check_tools
    [ -z "$MISSING" ] || die "아직 빠진 도구:$MISSING (새 터미널에서 다시 실행해 보세요)"
  fi
  echo "도구 준비 완료."
  if [ "$CHECK" = 0 ] && [ "$VERIFY" = 1 ]; then
    echo "검증: debug 프리셋으로 구성, 빌드, 테스트"
    cmd_test debug || die "검증 실패: 위 출력을 확인하세요."
    echo "검증 완료. 개발을 시작할 수 있습니다."
  fi
}

cmd_build() {
  preset=${1:-debug}
  cd "$ROOT" || exit 1
  cmake --preset "$preset" >/dev/null || die "구성 실패 (cmake --preset $preset)"
  cmake --build --preset "$preset"
}

cmd_test() {
  preset=${1:-debug}; [ $# -gt 0 ] && shift
  cmd_build "$preset" || return 1
  ctest --preset "$preset" "$@"
}

cmd_install() {
  cmd_build release || die "release 빌드 실패"
  if [ $# -gt 0 ]; then
    "$ROOT/build/release/bbnc" self install --prefix "$1"
  else
    "$ROOT/build/release/bbnc" self install
  fi
}
cmd_uninstall() {
  bbnc_bin="$ROOT/build/release/bbnc"
  [ -x "$bbnc_bin" ] || cmd_build release || die "release 빌드 실패"
  if [ $# -gt 0 ]; then
    "$bbnc_bin" self uninstall --prefix "$1"
  else
    "$bbnc_bin" self uninstall
  fi
}
cmd_package() {
  cmd_test release || die "release 빌드·테스트 실패"
  ver=$("$ROOT/build/release/bbnc" version | sed 's/^bbnc //')
  case "$ENV" in linux) os=linux ;; macos) os=macos ;; ucrt64) os=windows ;; esac
  case "$(uname -m)" in x86_64|amd64) cpu=x64 ;; arm64|aarch64) cpu=arm64 ;; *) cpu=$(uname -m) ;; esac
  plat="$os-$cpu"
  name="bibian-$ver-$plat"
  dist="$ROOT/dist"; dir="$dist/$name"
  rm -rf "$dir"; mkdir -p "$dir/bin/$plat" "$dir/examples" || die "dist 폴더를 만들 수 없습니다"
  exe=bbnc
  if [ "$ENV" = ucrt64 ]; then exe=bbnc.exe; fi
  binary="$dir/bin/$plat/$exe"
  cp "$ROOT/build/release/$exe" "$binary" && strip "$binary" || die "배포 실행 파일 준비 실패"
  if [ "$ENV" = macos ]; then
    codesign --force --sign - "$binary" || die "macOS 실행 파일 서명 실패"
  fi
  cp "$ROOT/packaging/README.md" "$dir/" &&
    cp "$ROOT/examples/"*.bbn "$ROOT/examples/input.txt" "$dir/examples/" || die "배포 파일 준비 실패"
  (cd "$dist" && tar czf "$name.tar.gz" "$name") || die "묶기 실패"
  echo "묶음: $dist/$name.tar.gz"
}

cmd_golden() {
  preset=${1:-debug}
  cmd_build "$preset" || return 1
  cmake --build --preset "$preset" --target update-golden && echo "갱신 완료. 'git diff tests/'로 바뀐 내용을 확인한 뒤 커밋하세요."
}

detect_env
sub=${1:-help}; [ $# -gt 0 ] && shift
case "$sub" in
  env) echo "환경: $ENV, 패키지 관리자: ${PM:-없음}" ;;
  setup) cmd_setup "$@" ;;
  build) cmd_build "$@" ;;
  test) cmd_test "$@" ;;
  golden) cmd_golden "$@" ;;
  install) cmd_install "$@" ;;
  uninstall) cmd_uninstall "$@" ;;
  package) cmd_package ;;
  clean) rm -rf "$ROOT/build" && echo "build/ 삭제" ;;
  help|-h|--help) sed -n '2,19p' "$SELF" ;;
  *) echo "알 수 없는 명령: $sub ('help' 참고)"; exit 2 ;;
esac

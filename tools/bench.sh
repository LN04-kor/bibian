#!/usr/bin/env sh
# bibian 스트레스·확장성 측정 (devtest 브랜치 CI가 실행한다. 로컬에서도 같다).
#
#   sh tools/bench.sh [bbnc 경로] [출력 폴더]     (기본: build/release/bbnc, build/bench)
#
# 1) 확장성: 입력 크기를 N → 2N으로 늘렸을 때 시간 비율. 선형이면 약 2. 비율이 LIMIT(기본 2.6)를
#    넘으면 제곱 시간 같은 구조적 결점으로 보고 실패한다 (시간이 너무 짧은 경우는 판정하지 않는다).
#    컴파일러가 죽어도(종료 코드 128 이상) 실패. 너무 깊은 중첩은 충돌이 아니라 P0023이어야 한다.
# 2) 실행 성능: 생성된 프로그램의 깊은 복사·이동·재귀 호출 시간 (기록만).
# GNU time이 있으면 검사, C 출력, 실행의 최대 RSS(KiB)도 기록한다.
# 결과: <출력 폴더>/bench.md (GitHub 작업 요약에도 붙는다). 종료 코드: 0 통과, 1 확장성 실패, 2 잘못된 사용
set -u
ROOT=$(cd "$(dirname "$0")/.." && pwd)
BBNC=${1:-$ROOT/build/release/bbnc}
OUT=${2:-$ROOT/build/bench}
LIMIT=${BENCH_LIMIT:-2.6}
MIN_MS=${BENCH_MIN_MS:-40}
[ -x "$BBNC" ] || { echo "bbnc 없음: $BBNC (sh tools/dev.sh build release)"; exit 2; }
mkdir -p "$OUT"
MD="$OUT/bench.md"
FAIL=0
GNU_TIME=$(command -v gtime || command -v time || :)
if [ -n "$GNU_TIME" ] && ! "$GNU_TIME" --version 2>/dev/null | grep -q 'GNU Time'; then
  GNU_TIME=
fi

now_ms() { date +%s%N | awk '{ printf "%d", $1 / 1000000 }'; }

# 가장 빠른 3회 중 최솟값 (ms)
time_cmd() {
  best=""
  for _ in 1 2 3; do
    s=$(now_ms); "$@" >/dev/null 2>&1; e=$(now_ms)
    t=$((e - s)); if [ -z "$best" ] || [ "$t" -lt "$best" ]; then best=$t; fi
  done
  echo "$best"
}

# 별도 실행으로 RSS를 측정하고 대상 프로그램의 종료 코드를 그대로 돌려준다.
peak_cmd() {
  if [ -n "$GNU_TIME" ]; then
    "$GNU_TIME" -q -f '%M' -o "$OUT/.peak-rss" "$@" >/dev/null 2>&1
    status=$?
    cat "$OUT/.peak-rss"
  else
    "$@" >/dev/null 2>&1
    status=$?
    echo '—'
  fi
  return "$status"
}

# gen <종류> <N> <파일>
gen() {
  awk -v kind="$1" -v n="$2" -v out="$3" -v base="$(basename "$3")" 'BEGIN {
    print "use std::io\n"
    if (kind == "funcs") {
      for (i = 0; i < n; i++) printf "int F%d(int a) {\n    int x = a + %d\n    return x * 2\n}\n", i, i
      print "void Main() {\n    io::PrintLn(F1(2))\n}"
    } else if (kind == "unknown") {
      for (i = 0; i < n; i++) printf "int F%d(int a) {\n    int x%d = a + 1\n    return y%d + x%d\n}\n", i, i, i, i
      print "void Main() {\n}"
    } else if (kind == "dup") {
      for (i = 0; i < n; i++) printf "int G%d() {\n    return 1\n}\nint G%d() {\n    return 2\n}\n", i, i
      print "void Main() {\n}"
    } else if (kind == "assign") {
      print "void Main() {\n    int a = 0"
      for (i = 0; i < n; i++) printf "    a = a + %d\n", i % 7
      print "    io::PrintLn(a)\n}"
    } else if (kind == "locals") {
      print "void Main() {"
      for (i = 0; i < n; i++) printf "    int v%d = %d\n", i, i % 7
      print "    io::PrintLn(v0)\n}"
    } else if (kind == "nested") {
      print "void Main() {\n    int a = 0"
      for (i = 0; i < n; i++) print "    if (a < 100) {"
      print "    a = a + 1"
      for (i = 0; i < n; i++) print "    }"
      print "    io::PrintLn(a)\n}"
    } else if (kind == "chain") {
      printf "void Main() {\n    int a = 1\n    int b = a"
      for (i = 0; i < n; i++) printf " + 1"
      print "\n    io::PrintLn(b)\n}"
    } else if (kind == "files") {
      # 라이브러리 파일 n개: <파일>.lib/m<i>.bbn, 앞 파일이 다음 파일을 가져온다 (깊은 사슬 + 넓은 use)
      dir = out ".lib"
      system("mkdir -p \"" dir "\"")
      for (i = 0; i < n; i++) {
        f = dir "/m" i ".bbn"
        if (i + 1 < n) printf "use \"m%d.bbn\"\n\n", i + 1 > f
        printf "pub int F(int a) {\n    return a + %d\n}\n", i > f
        close(f)
        printf "use \"%s/m%d.bbn\"\n", base ".lib", i
      }
      print "void Main() {\n    io::PrintLn(m0::F(1))\n}"
    } else if (kind == "enum") {
      # 값 n개인 enum, 값마다 쓰는 자리 하나, 갈래 n개인 match 하나
      printf "enum E {"
      for (i = 0; i < n; i++) printf "%s V%d", (i ? "," : ""), i
      print " }\nvoid Main() {\n    E c = E.V0"
      for (i = 0; i < n; i++) printf "    c = E.V%d\n", i
      print "    int s = 0\n    match (c) {"
      for (i = 0; i < n; i++) printf "        V%d { s = s + %d }\n", i, i % 7
      print "    }\n    io::PrintLn(s, c)\n}"
    } else if (kind == "consts") {
      # const n개, 앞의 const로 계산 (선언 순서)
      print "const int C0 = 1"
      for (i = 1; i < n; i++) printf "const int C%d = C%d + %d\n", i, i - 1, i % 3
      print "void Main() {\n    io::PrintLn(C" (n - 1) ")\n}"
    } else if (kind == "owned") {
      print "void Main() {"
      for (i = 0; i < n; i++) printf "    str s%d = \"x\"\n    str t%d = s%d\n    t%d = \"y\"\n", i, i, i, i
      print "}"
    }
  }' > "$3"
}

{
  echo "# bibian bench ($($BBNC version), $(uname -s) $(uname -m))"
  echo
  echo "## 확장성 (N → 2N, 선형이면 비율 약 2, 한계 $LIMIT)"
  echo
  echo "| 경우 | 명령 | N | N ms | 2N ms | 비율 | N KiB | 2N KiB | 판정 |"
  echo "|---|---|---|---|---|---|---|---|---|"
} > "$MD"

scale() { # scale <종류> <명령> <N>
  kind=$1; cmd=$2; n=$3; n2=$((n * 2))
  gen "$kind" "$n" "$OUT/$kind-$n.bbn"; gen "$kind" "$n2" "$OUT/$kind-$n2.bbn"
  CRASH=0
  BAD_STATUS=0
  expected=0
  case "$kind" in unknown|dup|nested|chain) expected=1 ;; esac
  t1=$(time_cmd "$BBNC" $cmd "$OUT/$kind-$n.bbn")
  rss1=$(peak_cmd "$BBNC" "$cmd" "$OUT/$kind-$n.bbn"); status=$?; [ "$status" -ge 128 ] && CRASH=1; [ "$status" -ne "$expected" ] && BAD_STATUS=1
  t2=$(time_cmd "$BBNC" $cmd "$OUT/$kind-$n2.bbn")
  rss2=$(peak_cmd "$BBNC" "$cmd" "$OUT/$kind-$n2.bbn"); status=$?; [ "$status" -ge 128 ] && CRASH=1; [ "$status" -ne "$expected" ] && BAD_STATUS=1
  ratio=$(awk -v a="$t1" -v b="$t2" 'BEGIN { if (a < 1) a = 1; printf "%.2f", b / a }')
  verdict="통과"
  if [ "$CRASH" = 1 ]; then verdict="**컴파일러 충돌**"; FAIL=1
  elif [ "$BAD_STATUS" = 1 ]; then verdict="**예상 종료 코드 불일치**"; FAIL=1
  elif [ "$t2" -lt "$MIN_MS" ]; then verdict="짧아서 판정 안 함"
  elif awk -v r="$ratio" -v l="$LIMIT" 'BEGIN { exit !(r > l) }'; then verdict="**실패**"; FAIL=1; fi
  echo "| $kind | $cmd | $n | $t1 | $t2 | $ratio | $rss1 | $rss2 | $verdict |" >> "$MD"
}

scale funcs check 40000
scale funcs emit-c 20000
scale unknown check 20000
scale dup check 20000
scale assign check 150000
scale locals check 200000
scale nested check 20000
scale chain check 100000
scale owned check 100000
scale files check 8000
scale enum check 40000
scale enum emit-c 20000
scale consts check 100000

# ---------- 실행 성능 ----------
{
  echo
  echo "## 실행 성능 (생성된 프로그램, 3회 중 최소)"
  echo
  echo "| 경우 | ms | 최대 RSS (KiB) |"
  echo "|---|---|---|"
} >> "$MD"

run_case() { # run_case <이름> <소스>
  printf '%s\n' "$2" > "$OUT/$1.bbn"
  if "$BBNC" build "$OUT/$1.bbn" -o "$OUT/$1.exe" >/dev/null 2>&1; then
    t=$(cd "$OUT" && time_cmd "./$1.exe")
    if rss=$(peak_cmd "$OUT/$1.exe"); then
      echo "| $1 | $t | $rss |" >> "$MD"
    else
      echo "| $1 | 실행 실패 | $rss |" >> "$MD"; FAIL=1
    fi
  else
    echo "| $1 | 빌드 실패 | — |" >> "$MD"; FAIL=1
  fi
}

run_case array_copy 'void Main() {
    int[] a = []
    loop range(int i = 0 until 4000000) {
        a.Push(i)
    }
    int[] b = a
    b.Push(1)
}'
run_case array_move 'void Main() {
    int[] a = []
    loop range(int i = 0 until 4000000) {
        a.Push(i)
    }
    int[] b <- a
    b.Push(1)
}'
run_case fib32 'use std::io

int Fib(int n) {
    if (n < 2) {
        return n
    }
    return Fib(n - 1) + Fib(n - 2)
}

void Main() {
    io::PrintLn(Fib(32))
}'


# C comparison: compile identical recursive workload using the same backend.
compare_c() {
  cc=${BBN_CC:-cc}
  export BBN_CC="$cc"
  export BBN_CFLAGS="-O2"
  cat > "$OUT/fib_c.c" <<'EOF'
#include <stdint.h>
#include <stdio.h>
static int64_t fib(int64_t n) {
    if (n < 2) return n;
    return fib(n - 1) + fib(n - 2);
}
int main(void) {
    printf("%lld\n", (long long)fib(40));
    return 0;
}
EOF
  sed 's/Fib(32)/Fib(40)/' "$OUT/fib32.bbn" > "$OUT/fib40.bbn"
  "$cc" -std=c11 -O2 "$OUT/fib_c.c" -o "$OUT/fib_c.exe" || return 1
  "$BBNC" build "$OUT/fib40.bbn" -o "$OUT/fib_bbn.exe" || return 1
  for lang in c bbn; do
    exe="$OUT/fib_$lang.exe"
    result=$("$exe") || return 1
    [ "$result" = 102334155 ] || return 1
  done
  {
    echo
    echo "## C comparison (Fib(40), -O2, 3-run minimum)"
    echo
    "$cc" --version | head -n 1
    echo
    echo '| language | ms | RSS KiB | binary bytes |'
    echo '|---|---:|---:|---:|'
    for lang in c bbn; do
      exe="$OUT/fib_$lang.exe"
      t=$(time_cmd "$exe")
      rss=$(peak_cmd "$exe") || return 1
      bytes=$(wc -c < "$exe")
      echo "| $lang | $t | $rss | $bytes |"
    done
  } >> "$MD"
}
compare_c || FAIL=1

[ -n "${GITHUB_STEP_SUMMARY:-}" ] && cat "$MD" >> "$GITHUB_STEP_SUMMARY"
cat "$MD"
[ "$FAIL" = 0 ] || { echo "확장성 실패: 위 표의 **실패** 줄을 보세요."; exit 1; }

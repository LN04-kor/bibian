# 표준 라이브러리 분리와 입력 (0.0.3) 구현 계획

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** std 함수를 컴파일러 하드코딩에서 `runtime/std/<모듈>.c` 파일 하나씩으로 옮기고, `io.Scan`, `ToInt(str)`/`ToFloat(str)`, `ToStr`, `text.Split`을 더한다.

**Architecture:** 모듈 C 파일 안의 `//bbn <시그니처>` 줄을 bbnc가 자기 렉서·파서로 읽어, 본문 없는 `N_FUNC`(`FF_EXTERN`)로 AST 끝에 붙인다. 이후 resolve·types·own·lower는 사용자 함수와 같은 길을 가고, emit_c는 C 이름 `bbn_std_<모듈>_<함수>`와 첫 인자 `bbn_where`만 다르게 낸다. 생성 C에는 코어 런타임 + `use`한 모듈의 C만 들어간다.

**Tech Stack:** C11, CMake 3.21 + Ninja, ctest 골든 테스트, `tools/dev.sh`.

**Spec:** `docs/superpowers/specs/2026-12-07-std-modules-design.md`

## Global Constraints

- 언어 문법은 늘리지 않는다. `extern` 같은 사용자 문법 없음.
- std 함수 추가 = `runtime/std/<모듈>.c` 한 파일 수정. 컴파일러·CMake 수정 없이 동작해야 한다 (`file(GLOB ... CONFIGURE_DEPENDS)`).
- C 이름 `bbn_std_<모듈>_<함수>`. 첫 매개변수 `const char *bbn_where`. 그다음은 사용자 함수 규약: Fail이면 `bool` 반환 + (`T *bbn_out`) + `bbn_str *bbn_err`, 그 뒤 매개변수(값으로, 읽기 전용 빌림). 반환값은 호출자 소유.
- `Print`/`PrintLn`은 `//bbn intrinsic <이름>`으로 모듈 소속만 등록하고 지금의 `BI_PRINT`/`BI_PRINTLN` 처리를 유지한다.
- 모듈 C 파일끼리 서로 부르지 않는다. 공용 도우미는 `runtime/bbn_rt.c`.
- `io.Scan`: 엔터까지 한 줄, `\n`/`\r\n` 제거, 입력 끝이면 런타임 오류(101). 읽기 전 `fflush(stdout)`. Windows 콘솔은 `ReadConsoleW` → UTF-8.
- `ToInt`·`ToFloat`만 `str`을 받는다 (`ToI8`..`ToU64`는 바꾸지 않는다). 앞뒤 공백(스페이스, 탭) 허용, 선택 부호 `+`/`-`, 10진 숫자 1개 이상. 잘못된 형식·범위 밖은 런타임 오류 `cannot convert "<s>" to '<type>'`. `ToFloat`은 `1e3` 허용, `nan`/`inf` 불허.
- `ToStr(x)`: 정수 타입, `float`, `bool` → 새 `str`. `float`은 `PrintLn`과 같은 형식. `str` 인자는 T0005.
- `str[] text.Split(str s, str sep)`: `sep`으로 나누고 빈 조각은 항상 버린다. 빈 `sep`은 런타임 오류.
- 생성 C는 `-Wall -Wextra -Werror`로 컴파일되어야 한다. debug/asan/release 프리셋 모두 통과. 사용자용 `.ps1`/출력은 영어, ASCII.
- 버전 `0.0.3-alpha.1`.

## Review Focus

1. 사용자가 `Scan`, `Split` 같은 이름의 자기 함수를 만들거나 `io`라는 변수를 쓸 때: 지금과 같이 동작해야 한다 (std 함수는 전역 이름이 아니다). → Task 3에 `tests/run/user_names.bbn`.
2. `use std.io { Scan }` 목록 밖의 함수 호출, 없는 함수(`io.Scann`)의 R0012/R0013 문구가 그대로. → Task 3의 errors 골든 확인.
3. `ToInt`에 `"9223372036854775808"`, `"-9223372036854775808"`, `""`, `"+"`, `" 7 "`, `"1.5"`; `ToFloat("1e309")`(범위 밖), `ToStr(-0.0)`. → Task 4 테스트.
4. `Scan` 입력에 CRLF, 마지막 줄 줄바꿈 없음, 빈 줄, 한글, 매우 긴 줄(100 KB). → Task 5 테스트.
5. `use` 하지 않은 모듈의 C가 생성 C에 없음, `Print`만 쓰는 프로그램이 `fs` 코드를 갖지 않음. → Task 3의 emit 테스트.

---

### Task 1: std 모듈 표와 내장

**Files:**
- Create: `runtime/std/io.c`, `runtime/std/fs.c`, `src/std/std.h`, `src/std/std.c`, `cmake/embed_std.cmake`, `tests/unit/std_test.c`
- Modify: `runtime/bbn_rt.c` (`bbn_read_file` 제거), `CMakeLists.txt` (std 내장 생성), `tests/tests.cmake` (unit/std)

**Interfaces:**
- Produces (`src/std/std.h`):
  - `int std_module_count(void);`
  - `const char *std_module_name(int m);` — 파일 이름에서 `.c`를 뗀 것 (`"fs"`)
  - `const char *std_module_source(int m);` — 모듈 C 전체 (NUL 끝)
  - `int std_module_find(const char *name);` — 없으면 -1
  - `void std_signatures(int m, Buf *out);` — 그 모듈의 `//bbn ` 줄 중 intrinsic이 아닌 것의 시그니처 텍스트를 한 줄씩(`"str | Fail ReadFile(str path)\n"`) 붙인다
  - `bool std_has_intrinsic(int m, const char *name);` — `//bbn intrinsic <name>` 줄이 있는가
- `runtime/std/fs.c`: `//bbn str | Fail ReadFile(str path)` + `BBN_FN bool bbn_std_fs_ReadFile(const char *bbn_where, bbn_str *bbn_out, bbn_str *bbn_err, bbn_str path)` (지금 `bbn_read_file` 본문, `(void)bbn_where;`)
- `runtime/std/io.c`: `//bbn intrinsic Print`, `//bbn intrinsic PrintLn` 두 줄 (Scan은 Task 5)

- [ ] **Step 1: 단위 테스트 `tests/unit/std_test.c` 작성** (기존 `cc_test.c`의 CHECK 방식)
  - `std_module_find("io") >= 0`, `std_module_find("fs") >= 0`, `std_module_find("nope") == -1`
  - 모든 모듈 m에 대해: `std_signatures`의 줄마다 함수 이름 N을 꺼내 `std_module_source(m)` 안에 `"bbn_std_<모듈>_N("` 문자열이 있는지 (시그니처와 C 함수 짝)
  - `std_has_intrinsic(io, "PrintLn")`, `!std_has_intrinsic(fs, "PrintLn")`
  - `fs`의 시그니처 텍스트 == `"str | Fail ReadFile(str path)\n"`
- [ ] **Step 2: 실행해서 실패 확인** — `sh tools/dev.sh test debug -R unit/std` → 빌드 실패(std.h 없음)
- [ ] **Step 3: 구현.** `cmake/embed_std.cmake`는 `runtime/std/*.c`를 이름순으로 읽어 `generated/bbn_std_embed.h`에 `static const char *const BBN_STD_NAMES[]`, `static const unsigned char *const BBN_STD_SRC[]`, `BBN_STD_COUNT`를 만든다 (바이트 배열 방식은 `cmake/embed.cmake`와 같게). CMake는 `file(GLOB BBN_STD_FILES CONFIGURE_DEPENDS runtime/std/*.c)`를 DEPENDS로 건다. `bbn_read_file`을 `fs.c`로 옮기고 이름을 바꾼다. 모듈 파일 머리에 "이 파일은 bbn_rt.c 뒤에 붙는다, 다른 std 파일을 부르지 않는다" 주석.
- [ ] **Step 4: 통과 확인** — `sh tools/dev.sh test debug -R unit/std` PASS. (이 시점에 run 테스트의 ReadFile은 아직 옛 경로를 쓰므로 Task 3까지 `emit_c`의 `bbn_read_file` 호출을 `bbn_std_fs_ReadFile(<where>, ...)`로 바꾸고 생성 C에 fs.c를 항상 붙여 둔다. 전체 테스트 PASS.)
- [ ] **Step 5: 커밋** `std: module table embedded from runtime/std/*.c`

### Task 2: 시그니처를 본문 없는 함수로 붙이기

**Files:**
- Modify: `src/parse/ast.h` (`FF_EXTERN = 1u << 1`, `N_FUNC` 주석: `c`: 외부 함수면 그 함수를 들인 `N_USE`), `src/parse/parse.h`, `src/parse/parse_item.c`, `src/std/std.c`, `src/std/std.h`, `src/driver/driver.c`
- Test: `tests/unit/std_test.c`

**Interfaces:**
- Consumes: Task 1의 `std_module_find`, `std_signatures`
- Produces:
  - `void parse_externs(Arena *arena, Ast *ast, const TokenList *toks, const Interner *in, Diags *diags, NodeId use);` — 토큰의 각 줄을 `<타입> <이름>(<매개변수>)`로 읽어 `N_FUNC`(b = 0, flags |= `FF_EXTERN`, c = `use`)를 만들고 `N_FILE`의 목록 **끝에** 붙인다 (목록은 `ast->lists`에 새 구간으로 복사해 다시 가리킨다). 본문 `{`가 오면 오류. 이동 매개변수(`<-`)는 P 오류.
  - `void std_attach(Arena *arena, Ast *ast, SourceMap *sm, Interner *in, Diags *diags);` — `N_FILE`의 `N_USE` 중 경로가 `std.<m>`이고 모듈이 있는 것마다: 시그니처 텍스트를 가상 파일 `"<std.m>"`로 `source_add`, `lex_file`, `parse_externs(..., use)`. 같은 모듈의 두 번째 `use`, 없는 모듈은 건너뛴다 (resolve가 알린다).
- 드라이버: `compile()`에서 `parse_file` 뒤, `dump parse` 출력 **뒤**, `resolve_file` 앞에 `std_attach`. 그래서 parse 골든은 바뀌지 않는다.

- [ ] **Step 1: 실패 테스트** — `std_test.c`에 `test_attach()`: 소스 `"use std.fs\nvoid Main() {\n}\n"`을 lex/parse 후 `std_attach`. `N_FILE`의 마지막 항목이 `N_FUNC`, `flags & FF_EXTERN`, 이름 `ReadFile`, `b == 0`, `c`가 `N_USE` 노드, 반환 타입 노드가 `N_TYPE_FAIL`. 오류 0개. `"use std.io\n..."`만이면 외부 함수 0개(intrinsic만 있음).
- [ ] **Step 2: 실패 확인** — `-R unit/std` FAIL (함수 없음)
- [ ] **Step 3: 구현** — `parse_item.c`의 `function_rest`를 재사용해 본문 대신 줄 끝을 기대하는 경로를 둔다 (`parse_externs`가 `Parser`를 기존 `ast`에 이어 쓰게 초기화).
- [ ] **Step 4: 통과 + 전체 테스트** — 외부 함수가 생겼지만 resolve 등은 아직 모르므로, 이 태스크에서는 `std_attach` 호출을 driver에 **넣지 않는다**(단위 테스트만). 전체 PASS.
- [ ] **Step 5: 커밋** `parse: std signatures become extern functions`

### Task 3: 외부 함수를 각 단계에 연결하고 옛 경로 제거

**Files:**
- Modify: `src/driver/driver.c` (std_attach 호출), `src/resolve/resolve.c`, `src/resolve/resolve.h` (`BI_READFILE` 삭제), `src/types/check.c`, `src/own/own.c`, `src/lower/lower.c`, `src/emit_c/emit_c.c`
- Test: `tests/run/user_names.bbn/.out`, `tests/run/emit_modules` (아래), 기존 골든 갱신

**Interfaces:**
- Consumes: Task 1 (`std_module_*`, `std_has_intrinsic`), Task 2 (`FF_EXTERN`, `N_FUNC.c`, `std_attach`)
- 동작:
  - resolve: `STD[]`, `funcs[4]`, `std_module_of`/`std_find`를 std 표 조회로 바꾼다. `use std.m`은 `UseInfo.std_index = m`. `io.F(...)`: intrinsic이면 지금처럼 `builtin_decl[BI_PRINT…]`, 아니면 `c == 그 use 노드`인 외부 `N_FUNC`의 선언(`D_FUNC`). 외부 함수는 **전역 이름으로 등록하지 않는다** (선언은 만들되 `global_add` 하지 않음). "unknown name 'ReadFile'; it is in 'std.fs'" 안내(현재 458행)는 모든 모듈의 시그니처 이름을 찾아 유지. R0011의 사용 가능 목록은 std 표 순서.
  - types: 외부 함수의 매개변수·반환 타입은 사용자 함수처럼 계산, 본문 검사 없음. `method_call`에서 `D_FUNC`(외부)면 사용자 함수 호출 검사(`call_user` 계열)로 보낸다. 호출 이름은 `"fs.ReadFile"`. `call_builtin`의 `BI_READFILE` 분기 삭제.
  - own: 외부 함수 본문 검사 건너뜀 (`b == 0`).
  - lower: 외부 함수는 `IrFunc`를 만들지 않는다. `build_call`에서 `N_METHOD_CALL`이라도 callee가 `D_FUNC`면 받는 값을 내리지 않는다.
  - emit_c: 코어 런타임 다음에 AST의 `use std.m` 모듈 소스만(중복 없이, 표 순서) 붙인다. 외부 callee는 이름 `bbn_std_<m>_<F>`, 첫 인자 `"<file>:<line>:<col>"`(`where()`로), 그다음은 사용자 함수 호출과 같다. `BI_READFILE` 분기 삭제. Task 1의 임시 처리 제거.

- [ ] **Step 1: 실패 테스트들**
  - `tests/run/user_names.bbn`: 사용자 함수 `int Scan(int x)`, `void Split()`; `use std.io`; 지역 변수 `int fs = 3`; `io.PrintLn(Scan(1), fs)` → `.out`은 `2 3`이 아닌 정확한 PrintLn 결과(구분자 없음: `23`)와 `exit: 0`.
  - `tests/tests.cmake`에 `emit/no_unused_modules`: `bbnc emit-c run/hello.bbn` 출력에 `bbn_std_fs_` 없음 (`FAIL_REGULAR_EXPRESSION "bbn_std_fs_"`, `PASS_REGULAR_EXPRESSION "int main"`), 그리고 `wordcount.bbn`(ReadFile 사용)의 emit-c에는 `bbn_std_fs_ReadFile\\(`가 있음.
- [ ] **Step 2: 실패 확인** — `sh tools/dev.sh test debug -R "user_names|no_unused"` FAIL
- [ ] **Step 3: 구현** (위 동작)
- [ ] **Step 4: 전체 테스트.** 바뀔 수 있는 골든: resolve 덤프(`fs.ReadFile`이 `-> builtin`에서 `-> func ReadFile <std.fs 위치>`로), `errors/`의 ReadFile 인자 개수 문구(`'fs.ReadFile' takes ...`), lower 덤프. 각 변화가 위 설명과 맞는지 diff를 읽고 `sh tools/dev.sh golden` 후 다시 PASS. asan 프리셋도 PASS.
- [ ] **Step 5: 커밋** `std: library functions are extern functions; emit only used modules`

### Task 4: ToInt/ToFloat가 문자열을 받고, ToStr 추가

**Files:**
- Modify: `src/resolve/resolve.h`·`resolve.c` (`BI_TOSTR`, 이름 `"ToStr"`; 변환 범위 `BI_TOINT..BI_TOFLOAT`의 정렬 규칙(`_Static_assert`)을 깨지 않게 `BI_TOSTR`은 그 범위 밖에 둔다), `src/types/check.c`, `runtime/bbn_rt.c`, `src/emit_c/emit_c.c`, `docs/ERRORS.md` (T0005 문구)
- Test: `tests/run/convert_str.bbn/.out`, `tests/run/convert_str_bad.bbn/.out`, `tests/run/convert_str_range.bbn/.out`, `tests/errors/convert_types.bbn/.err`

**Interfaces:**
- types: `ToInt`/`ToFloat`는 숫자 또는 `str`. 다른 `To…`는 숫자만 (문구 그대로). `ToStr`은 정수·`float`·`bool` → `T_STR`(소유). T0005 문구: `ToInt`/`ToFloat`는 `"'%s' cannot convert '%s'; it takes a number or a str"`, `ToStr`은 `"'ToStr' cannot convert '%s'; it takes a number or a bool"`.
- own: `ToStr` 결과는 소유 값(함수 호출 결과와 같다).
- runtime (`bbn_rt.c`, 코어):
  - `BBN_FN int64_t bbn_str_to_int(bbn_str s, const char *where);`
  - `BBN_FN double bbn_str_to_float(bbn_str s, const char *where);`
  - `BBN_FN bbn_str bbn_to_str_i(int64_t v); bbn_to_str_u(uint64_t v); bbn_to_str_f(double v); bbn_to_str_b(bool v);` — `bbn_to_str_f`와 `bbn_print_f`는 같은 서식 도우미를 쓴다.
  - 실패: `bbn_panic(where, "cannot convert \"%.*s\" to '%s'", ...)` (40바이트 넘으면 앞 40바이트 + `...`). 정수는 손으로 파싱(넘침 검사), 실수는 형식 검사 뒤 `strtod`(결과가 무한대면 범위 밖 오류).

- [ ] **Step 1: 테스트** — `convert_str.bbn`: `ToInt("42")`=42, `ToInt(" -7\t")`=-7, `ToInt("+5")`=5, `ToInt("-9223372036854775808")`, `ToFloat("3.5")`, `ToFloat("1e3")`=1000.0, `ToFloat(" -0.25 ")`, `ToStr(12)`+`ToStr(u8 값)`+`ToStr(2.5)`+`ToStr(true)`를 이어 붙여 출력, `ToStr(-0.0)`. `convert_str_bad.bbn`: `ToInt("abc")` → `convert_str_bad.bbn:L:C: runtime error: cannot convert "abc" to 'int'`, `exit: 101`. `convert_str_range.bbn`: `ToInt("9223372036854775808")` → 같은 문구, exit 101. `errors/convert_types.bbn`: `ToI32("7")`, `ToStr("x")`, `ToInt(true)` 각각 T0005.
- [ ] **Step 2: 실패 확인**
- [ ] **Step 3: 구현**
- [ ] **Step 4: 통과 + 전체 (debug, asan)**
- [ ] **Step 5: 커밋** `ToInt and ToFloat accept str; add ToStr`

### Task 5: io.Scan

**Files:**
- Modify: `runtime/std/io.c`
- Test: `tests/run/scan.bbn/.in/.out`, `tests/run/scan_crlf.bbn/.in/.out`, `tests/run/scan_eof.bbn/.in/.out`, `tests/run/scan_long.bbn` (+ `.in` 생성 방식 아래)

**Interfaces:**
- `//bbn str Scan()` + `BBN_FN bbn_str bbn_std_io_Scan(const char *bbn_where)`
- 동작: `fflush(stdout)`; 한 줄을 동적 버퍼로 읽는다; 끝 `\n`과 그 앞 `\r` 제거; 읽은 바이트 0개로 EOF면 `bbn_panic(bbn_where, "no more input")`. Windows: `GetStdHandle(STD_INPUT_HANDLE)` + `GetConsoleMode` 성공이면 `ReadConsoleW`로 한 줄 읽어 `WideCharToMultiByte(CP_UTF8)`, 아니면 바이트 경로.

- [ ] **Step 1: 테스트** — `scan.bbn`: `io.Print("name: ")`, `str n = io.Scan()`, `int a = ToInt(io.Scan())`, 빈 줄 한 번 읽고 `Len()` 0 출력; `.in`은 `bibian\n 41 \n\n한글` (마지막 줄 줄바꿈 없음) → `.out`에 `name: ` 뒤 출력들과 `한글`. `scan_crlf.in`은 `a\r\nb\r\n` → `a`,`b` 길이 1씩. `scan_eof.bbn`: 입력 한 줄인데 두 번 Scan → 두 번째에서 `scan_eof.bbn:L:C: runtime error: no more input`, exit 101. `scan_long`: `.in` 파일을 저장소에 두지 않고 `tests/tests.cmake`에서 configure 때 100000자 한 줄을 생성, `Len()` = 100000.
- [ ] **Step 2: 실패 확인**
- [ ] **Step 3: 구현**
- [ ] **Step 4: 통과 + 전체 (debug, asan, release)**
- [ ] **Step 5: 커밋** `std.io: Scan reads one line`

### Task 6: std.text Split

**Files:**
- Create: `runtime/std/text.c`
- Test: `tests/run/text.bbn/.out`, `tests/run/text_split_empty.bbn/.out`

**Interfaces:**
- `//bbn str[] Split(str s, str sep)` → `BBN_FN bbn_arr bbn_std_text_Split(const char *bbn_where, bbn_str s, bbn_str sep)` (원소 `bbn_str`, 조각마다 새로 할당, 빈 조각은 넣지 않음); 빈 sep → `bbn_panic(bbn_where, "Split separator is empty")`

- [ ] **Step 1: 테스트** — `text.bbn`: `Split("  1  2 ", " ")` → `1`,`2`; `Split("1,,2", ",")` 길이 2; `Split("a--b----c", "--")` → `a`,`b`,`c`; `Split("", ",")` 길이 0; `Split("abc", ",")` → `abc`; 한글 `Split("가 나", " ")`; 스펙 9a의 합계 예. `text_split_empty.bbn` → `runtime error: Split separator is empty`, exit 101. asan으로 누수 없음.
- [ ] **Step 2: 실패 확인** — `R0011 unknown library`
- [ ] **Step 3: 구현** (컴파일러 수정 없이 파일 하나만 추가되는지가 이 태스크의 검증이기도 하다. 다른 파일을 고쳐야 했다면 그 이유를 커밋 메시지에 적는다)
- [ ] **Step 4: 통과 + 전체 (debug, asan, release)**
- [ ] **Step 5: 커밋** `std.text: Split`

### Task 7: 문서와 버전

**Files:**
- Modify: `CMakeLists.txt` (`project(... VERSION 0.0.3)`, `BIBIAN_PRERELEASE "alpha.1"`), `packaging/README.md` (첫 프로그램 아래 "입력 받기" 짧은 예: `ToInt(io.Scan())`), spec 상태를 "승인됨"으로, `docs/ERRORS.md` (바뀐 문구)
- [ ] **Step 1:** 변경 후 `bbnc version` → `bbnc 0.0.3-alpha.1`
- [ ] **Step 2:** debug/asan/release 전체 PASS, 커밋 메시지에 `[full-ci]`, push 후 CI 3 OS 확인
- [ ] **Step 3: 커밋** `version 0.0.3-alpha.1 [full-ci]`

## 실기 확인 (자동화 밖, 소유자)

- Windows 한국어 콘솔(구형 conhost와 Windows Terminal)에서 `Scan`으로 한글 입력.

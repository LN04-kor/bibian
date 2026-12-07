# 표준 라이브러리 분리와 입력 (0.0.3) 설계

상태: 승인됨 (2026-12-07 11:31 KST), 구현 완료 (dev, 0.0.3-alpha.1). "[결정]"은 소유자가 정한 것, "[Claude 판단]"은 Claude가 권하는 것으로 소유자 확인이 필요하다.

> **표기 변경 [결정 2026-12-07 11:58 KST]**: 라이브러리 경로와 호출은 `::`를 쓴다. `use std::io`, `io::PrintLn(...)`, `fs::ReadFile(...)`, `text::Split(...)`. 아래 본문의 `.` 표기(`io.Scan` 등)는 이 결정 전에 쓴 것이다. 라이브러리 이름은 값·함수·타입과 다른 이름 공간에 있어서 `use std::text`와 `str text`를 함께 쓸 수 있다. 옛 표기는 고치는 법을 알려 주는 오류다: `use std.io` → P0024, `io.PrintLn(...)` → R0015, use 하지 않은 라이브러리 `fs::F` → R0016. 접두사 없이 부르는 방식(목록 import, 전체 풀기)은 검토 뒤 채택하지 않았다 (11:55).

## 1. 왜

지금 std 함수는 컴파일러 안에 하드코딩된 "내장 함수"다. `fs.ReadFile` 하나가 4개 패스, 5곳에 흩어져 있다.

| 곳 | 하는 일 |
|---|---|
| `src/resolve/resolve.h` | `Builtin` 열거형에 `BI_READFILE` |
| `src/resolve/resolve.c` | 모듈표 `STD[]`와 이름표 `BUILTIN_NAMES` |
| `src/types/check.c` | `call_builtin`의 인자 개수와 타입 검사 (손으로 작성) |
| `src/emit_c/emit_c.c` | `emit_call`의 전용 분기 (C 호출문을 손으로 작성) |
| `runtime/bbn_rt.c` | 구현 `bbn_read_file` |

함께 드러난 문제:

- 모듈표가 `Builtin funcs[4]` 고정 배열이다. 한 모듈에 함수를 5개 넣으면 조용히 잘린다.
- 런타임 전체가 모든 생성 C에 들어간다. `use`하지 않은 모듈의 코드도 들어간다.
- 함수마다 타입 검사와 호출 생성을 손으로 쓰니, 사용자 함수와 규칙이 갈라질 수 있다 (인자 개수 오류 문구, 빌림 규칙, Fail 전파).

소유자 요구 [결정]: std에 무엇을 더할 때마다 여러 곳을 뜯어고치지 않는 구조로 바꾼다. 입력을 `io`에 더한다. 버전은 0.0.3.

## 2. 고른 방식 [결정: 카드 2026-12-07 11:10 KST]

**등록표 + 모듈별 C 파일.** 언어 문법은 늘리지 않는다. std 모듈 하나는 C 파일 하나이고, 그 안에 bibian 시그니처와 C 구현이 함께 있다. 컴파일러는 시그니처를 읽어 std 함수를 "본문이 C에 있는 보통 함수"로 다룬다.

고르지 않은 것: `.bbn` 선언 + `extern` 문법(언어 표면이 늘고 v0.2 모듈 로더를 먼저 만들어야 함), std를 bibian으로 작성(FFI·모듈·문자열 처리가 다 필요해서 v0.2 이후).

## 3. 목표와 하지 않는 것

목표:
- std 함수 하나 추가 = **파일 하나**(`runtime/std/<모듈>.c`)에 시그니처 한 줄 + C 함수. 컴파일러 코드는 건드리지 않는다.
- 새 std 모듈 추가 = 파일 하나 추가. 빌드가 자동으로 찾는다.
- std 함수 호출의 타입 검사, 빌림·이동 검사, Fail 처리, C 호출 생성은 사용자 함수와 **같은 코드**를 지난다.
- 생성 C에는 `use`한 모듈의 C만 들어간다.
- `io.Scan` 추가, `ToInt` 등이 문자열을 받게 하기, 한 줄을 나누는 `std.text`.

하지 않는 것:
- 사용자 모듈(`use "file.bbn"`), 사용자 쪽 `extern`/FFI. v0.2에서 한다.
- 이동 매개변수(`T a <-`)를 받는 std 함수. 지금 필요한 함수가 없다 [Claude 판단].
- `Print`/`PrintLn`을 등록표로 옮기는 것. 가변 인자라서 시그니처로 표현할 수 없다. 이 둘만 컴파일러 고유 함수(intrinsic)로 남기되, 어느 모듈에 속하는지는 등록표가 정한다.
- 변환 `ToInt`..`ToFloat`, 내장 타입 메서드(`Len`, `ByteAt`, `Push` 등). std가 아니라 코어다 (Spec 6.11). 그대로 둔다.

## 4. 파일 배치

```
runtime/
  bbn_rt.c          코어 런타임: str, 배열, panic, 콘솔, 변환 (항상 들어간다)
  std/
    io.c            std.io:  Print, PrintLn (intrinsic), Scan
    fs.c            std.fs:  ReadFile
    text.c          std.text: Split
```

빌드(`cmake/embed.cmake`)는 `runtime/std/*.c`를 모두 찾아 bbnc 안에 문자열로 넣고, 모듈 이름(파일 이름)과 짝지은 표를 만든다. bbnc는 지금처럼 실행 파일 하나다. 모듈 파일이 늘어도 CMake를 고칠 필요가 없다 (`file(GLOB ... CONFIGURE_DEPENDS)`).

## 5. 등록 형식

모듈 C 파일 안에서 `//bbn ` 로 시작하는 줄이 bibian 시그니처다. 바로 아래에 그 C 구현이 온다.

```c
/* std.fs: 파일 */

//bbn str | Fail ReadFile(str path)
BBN_FN bool bbn_std_fs_ReadFile(bbn_str *bbn_out, bbn_str *bbn_err, bbn_str path) {
    ...
}
```

규칙:
- 시그니처는 bibian 함수 머리 문법 그대로다 (본문 `{ }` 없음). bbnc가 **자기 파서**로 읽으므로 언어와 어긋날 수 없다.
- 매개변수와 반환에는 내장 타입과 그 배열(`[T]`), `T | Fail`만 쓴다. 구조체는 아직 없다.
- C 이름은 `bbn_std_<모듈>_<함수>`로 고정한다. 시그니처에서 기계적으로 나온다.
- `//bbn intrinsic Print` 같은 줄은 "이 모듈에 속하는 컴파일러 고유 함수"를 뜻한다 (Print, PrintLn만).
- 모듈 사이의 공용 도우미는 코어 런타임(`bbn_rt.c`)에 둔다. 모듈 C 파일끼리는 서로 부르지 않는다. 그래서 모듈마다 따로 넣고 빼도 된다.

## 6. C 호출 규약 [Claude 판단]

사용자 함수가 이미 쓰는 규약에 호출 위치 하나만 더한다. 그래서 `emit_c`의 사용자 함수 호출 경로를 이름과 첫 인자만 바꿔 재사용한다.

| bibian | C |
|---|---|
| `T F(A a, B b)` | `T bbn_std_m_F(const char *bbn_where, A a, B b)` |
| `T \| Fail F(A a)` | `bool bbn_std_m_F(const char *bbn_where, T *bbn_out, bbn_str *bbn_err, A a)`. 성공이면 true와 `*bbn_out`, 실패면 false와 `*bbn_err`(이유 문자열, 호출자가 소유) |
| `void \| Fail F(A a)` | `bool bbn_std_m_F(const char *bbn_where, bbn_str *bbn_err, A a)` |
| 위치 | 모든 std C 함수의 첫 매개변수는 `const char *bbn_where`(호출 위치 `"file.bbn:3:9"`)다. 런타임 오류(`Scan`의 입력 끝, `Split`의 빈 구분자)를 위치와 함께 내기 위해서다. 사용자 함수에는 없다 [Claude 판단] |
| 매개변수 | 읽기 전용 빌림. 값으로 넘긴다 (str, 배열은 구조체 복사이고 내용은 복사하지 않는다). 구현은 받은 것을 해제하거나 보관하지 않는다 |
| 반환값 | 소유권이 호출자에게 간다 (str, 배열은 새로 할당한 것) |

## 7. 컴파일러 변경

핵심: std 시그니처를 읽어 **본문 없는 함수 선언**으로 만든다. 그러면 resolve·types·own·lower는 사용자 함수와 같은 길을 간다.

1. **std 표** (`src/std/`, 새로 만듦): 내장된 모듈 소스 목록, 이름으로 모듈 찾기, 모듈의 시그니처 줄 꺼내기.
2. **parse**: 시그니처 한 줄을 함수 머리로 읽는 입구를 더한다. 결과는 `N_FUNC`이고 `FF_EXTERN` 표시를 단다 (본문 없음). 위치는 SourceMap의 가상 파일 `<std.fs>`를 가리킨다.
3. **resolve**: `use std.X`를 만나면 그 모듈의 선언들을 모듈 소속으로 등록한다. `STD[]`, `funcs[4]`, `BI_PRINT`/`BI_PRINTLN`을 뺀 std용 `Builtin` 값이 사라진다. `fs.ReadFile` 호출은 `D_FUNC`(외부)를 가리킨다. 기존 오류 R0011~R0014의 문구는 그대로 둔다.
4. **types / own**: 바꿀 것이 거의 없다. `call_builtin`의 `BI_READFILE` 분기는 지운다.
5. **lower**: 외부 함수는 본문을 내리지 않는다.
6. **emit_c**: 외부 함수는 C 이름만 `bbn_std_<모듈>_<함수>`로 하고, 사용자 함수 호출 경로를 그대로 쓴다. `BI_READFILE` 전용 분기는 지운다. 코어 런타임 다음에 **이 프로그램이 `use`한 모듈의 C만** 붙인다.

예상 순효과: 컴파일러 코드는 줄어든다 (std 전용 분기 제거). 새 코드는 std 표와 시그니처 입구 정도다.

## 8. io.Scan [결정 2026-12-07 11:13, 11:19 KST]

```
str Scan()
```

- 소유자 결정: 이름은 C 사용자에게 익숙한 `Scan`. 입력 단위는 **엔터까지 한 줄**. 고전적인 `%d` 형식 대신 `int a = ToInt(io.Scan())`처럼 조합해서 쓴다.
- 주의 [Claude]: C `scanf`, Go `fmt.Scan`은 공백 단위로 읽는다. bibian `Scan`은 줄 단위라는 것을 문서 첫 줄에 적는다.
- 끝의 `\n`, `\r\n`을 뗀다. 마지막 줄에 줄바꿈이 없어도 그 줄을 돌려준다. 빈 줄은 빈 문자열이다.
- 입력이 끝났는데(EOF) 부르면 **런타임 오류로 종료**한다 (종료 코드 101, 위치 표시). Fail을 돌려주지 않는다 [결정: 카드 11:19]. 이유(소유자): 컴파일러 언어이니 잘못된 실행은 오류로 끝낸다. `ToInt`의 범위 밖 처리와 같은 방식이다.
- 읽기 전에 표준 출력을 비운다(fflush). 안 그러면 `io.Print("이름: ")`의 안내가 늦게 나온다.
- 줄 길이 제한 없음.
- Windows: 표준 입력이 콘솔이면 `ReadConsoleW`로 읽어 UTF-8로 바꾼다 (코드 페이지 UTF-8 + 바이트 읽기는 비 ASCII가 깨지는 콘솔이 있다고 알려져 있다). 파일·파이프는 바이트 그대로. **실기 확인 필요**.
- 알려진 한계: 입력 끝까지 읽는 반복(줄 수를 모르는 입력)은 쓸 수 없다. 필요해지면 실패를 돌려주는 별도 함수를 더한다 (Fail 이유를 읽는 방법과 함께).

```
use std.io

void Main() {
    io.Print("나이: ")
    int age = ToInt(io.Scan())
    io.PrintLn("내년에 ", age + 1)
}
```

## 9. 변환: ToInt(str), ToFloat(str), ToStr [결정 2026-12-07 11:19~11:28 KST]

- `ToInt`와 `ToFloat`가 `str`도 받는다. 반환은 `int`/`float`, 실패는 런타임 오류(`Fail` 아님) [결정]. 이전 명세에는 없었다 (오류 문서는 `ToInt("5")`를 T0005 예로 들었다).
- 받는 형식 [결정]: 앞뒤 공백(스페이스, 탭) 허용, 선택 부호(`-`, `+`), 10진 숫자 하나 이상. `0x`, 밑줄은 오류. `ToInt`에서 소수점은 오류. 범위 밖도 오류. `ToFloat`은 `1e3` 허용, `nan`/`inf` 불허.
- 오류 문구 예: `input.bbn:4:15: runtime error: cannot convert "abc" to 'int'`.
- `ToStr(x)` 추가: 정수, `float`, `bool`을 `str`로 바꾼다. 결과는 새 문자열(호출자 소유). `float`은 `PrintLn`과 같은 형식(소수점 아래 6자리, 끝의 0 정리) [Claude 판단]. 이미 `str`인 값은 T0005 (복사는 `=`로).
- 코어 변환이므로 `use` 없이 쓴다. 구현은 코어 런타임.
- 방향 [결정 11:28]: 변환 함수는 장기적으로 `ToInt`, `ToFloat`, `ToStr`, `ToType` 넷만 둔다. `ToType(값, 타입)`이 그 밖의 타입(`i32`, `u8`, 사용자 타입)을 맡는다. `ToI8`~`ToU64`는 `ToType`이 생길 때까지 **그대로 둔다** (지금 지우면 `i32` 등으로 바꿀 방법이 없다). 이들은 이번에 `str`을 받지 않는다.

## 9a. 배열 입력: text.Split [결정 2026-12-07 11:21, 11:28 KST]

- 한 줄 입력만 지원한다. 여러 줄에 걸친 값(공백 단위 읽기)은 지원하지 않는다 [결정]. C의 `scanf`+`fgets` 혼용 함정을 들이지 않는다.
- 입력 함수가 아니라 문자열 함수로 나눈다 (조합 방식) [결정]. 변환은 반복문에서 원소마다 `ToInt`.
- 함수는 하나 [결정]:

```
use std.text
str[] Split(str s, str sep)   // sep으로 나누고, 빈 조각은 버린다
```

- 빈 조각은 구분자와 상관없이 항상 버린다 [결정]. 그래서 `Split("  1  2 ", " ")` → `["1", "2"]`, `Split("1,,2", ",")` → `["1", "2"]`, `Split("", ",")` → `[]`. 구분자에 따라 동작이 바뀌는 특례는 없다.
- 대가: 빈 칸을 살려야 하는 형식(CSV의 빈 필드)은 표현할 수 없다. 탭은 공백으로 보지 않는다 (`" "`와 다른 구분자).
- `sep`이 빈 문자열이면 런타임 오류.

```
use std.io
use std.text

void Main() {
    str[] w = text.Split(io.Scan(), " ")
    int sum = 0
    loop range(int i = 0 until w.Len()) {
        sum = sum + ToInt(w[i])
    }
    io.PrintLn(sum)
}
```

비용: `Split`은 배열 하나와 조각마다 새 문자열을 할당한다. 반환은 호출자 소유.

## 10. 오류와 테스트

- 새 사용자 오류 코드는 없다. 외부 함수 호출 오류는 사용자 함수와 같은 코드(T0004 인자 개수 등)를 낸다. 지금 `ReadFile` 전용 문구 `'ReadFile' takes 1 argument`는 사용자 함수 문구 `'fs.ReadFile' takes ...`로 바뀔 수 있다. 골든 테스트에서 확인한다.
- 시그니처 줄이 잘못되면 bbnc 내부 오류다. 단위 테스트가 모든 모듈의 시그니처를 읽고, 시그니처마다 C 함수가 있는지(이름 짝) 확인한다. 사용자에게는 나타날 수 없다.
- 생성 C 검사: `use` 하지 않은 모듈의 C가 들어가지 않는지 골든으로 본다.
- run 테스트: Scan(입력 파일로: 여러 줄, 마지막 줄 줄바꿈 없음, CRLF, 빈 줄, 입력 끝 런타임 오류, 한글), ToInt(str) 경계값과 잘못된 형식.
- 지금처럼 debug/asan/release 프리셋과 `-Wall -Wextra -Werror`로 생성 C를 컴파일한다. Windows 콘솔 입력은 CI에서 볼 수 없다 (파이프만 가능). 콘솔 경로는 실기 확인 항목으로 남긴다.

## 11. 순서

1. std 표 + 시그니처 입구 + 외부 함수 선언 (`fs.ReadFile`을 옮겨서 동작이 같은지 확인. 사용자에게 보이는 변화 없음)
2. 필요한 모듈만 생성 C에 넣기
3. `ToInt`/`ToFloat`가 `str`을 받기, `ToStr`
4. `io.Scan`
5. `std.text`의 `Split`
6. 버전 0.0.3-alpha.1

## 12. 나중에

- `ToType(값, 타입)`과 `ToI8`~`ToU64` 정리. 소유자 메모(11:31): `ToInt`/`ToFloat`/`ToStr`도 `ToType`의 기능이므로 결국 `ToType` 하나로 통합될 수 있다. 이번 구현은 변환 처리를 한곳(`check.c`의 변환 분기, `emit_convert`)에 모아 통합을 쉽게 한다.
- Fail 이유를 읽는 방법, 그리고 입력 끝을 Fail로 돌려주는 입력 함수.

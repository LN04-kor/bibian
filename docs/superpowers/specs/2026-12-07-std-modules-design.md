# 표준 라이브러리 분리와 입력 (0.0.3) 설계

상태: 초안 (2026-12-07). "[결정]"은 소유자가 정한 것, "[Claude 판단]"은 Claude가 권하는 것으로 소유자 확인이 필요하다.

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
- `io.ReadLine` 추가, 문자열을 숫자로 바꾸는 방법 추가.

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
    io.c            std.io:  Print, PrintLn (intrinsic), ReadLine
    fs.c            std.fs:  ReadFile
    text.c          std.text: ParseInt, ParseFloat   (9절, 확인 대기)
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

사용자 함수가 이미 쓰는 규약을 그대로 쓴다. 그래서 `emit_c`의 사용자 함수 호출 경로를 이름만 바꿔 재사용한다.

| bibian | C |
|---|---|
| `T F(A a, B b)` | `T bbn_std_m_F(A a, B b)` |
| `T \| Fail F(A a)` | `bool bbn_std_m_F(T *bbn_out, bbn_str *bbn_err, A a)`. 성공이면 true와 `*bbn_out`, 실패면 false와 `*bbn_err`(이유 문자열, 호출자가 소유) |
| `void \| Fail F(A a)` | `bool bbn_std_m_F(bbn_str *bbn_err, A a)` |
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

## 8. io.ReadLine [Claude 판단, 확인 필요]

```
str | Fail ReadLine()
```

- 표준 입력에서 한 줄을 읽어 돌려준다. 끝의 `\n`과 `\r\n`은 뗀다.
- 입력이 끝나서(EOF) 더 읽을 것이 없으면 Fail. 마지막 줄에 줄바꿈이 없어도 그 줄은 성공으로 돌려준다.
- 읽기 전에 표준 출력을 비운다(fflush). 안 그러면 `io.Print("이름: ")` 다음의 입력 안내가 화면에 늦게 나온다.
- 줄 길이 제한 없음 (필요한 만큼 늘린다).
- Windows: 표준 입력이 콘솔이면 `ReadConsoleW`로 읽고 UTF-8로 바꾼다. 코드 페이지를 UTF-8로 바꾼 채 바이트로 읽으면 한글 같은 비 ASCII 문자가 깨지는 콘솔이 있다고 알려져 있다. 파일·파이프 입력은 바이트 그대로 읽는다. **실기 확인 필요** (한국어 Windows, Windows Terminal과 구형 콘솔).

알려진 한계: 지금 언어는 Fail 이유를 읽을 수 없다 (`try F() or { }`). 그래서 "입력 끝"과 "읽기 오류"를 프로그램이 구분하지 못한다. 대부분의 입력 반복에는 문제가 없지만, 이유를 읽는 방법은 따로 정해야 한다 (12절).

쓰는 모습:

```
use std.io

void Main() {
    io.Print("이름: ")
    str name = try io.ReadLine() or {
        return
    }
    io.PrintLn("안녕, ", name)
}
```

## 9. 문자열을 숫자로 [Claude 판단, 확인 필요]

입력을 받아도 지금은 숫자로 바꿀 방법이 없다 (`ToInt`는 숫자만 받는다). 그래서 ReadLine만 더하면 쓸모가 절반이다.

권장: 이름을 `To…`와 다르게 짓고 std에 둔다.

```
use std.text
int | Fail ParseInt(str s)      // "42", "-7". 앞뒤 공백, "+", "0x", 밑줄은 받지 않는다. 범위 밖이면 Fail
float | Fail ParseFloat(str s)  // "3.5", "-0.25", "1e3". "nan", "inf"는 받지 않는다
```

이유:
- `ToInt(x)`는 "실패하지 않는 변환"이다 (범위 밖은 런타임 오류). 문자열 해석은 정상적으로 실패할 수 있으므로 `| Fail`이어야 한다. 같은 이름이 인자 타입에 따라 실패 여부가 바뀌면 코드만 보고 비용과 실패를 알 수 없다. bibian 원칙(숨은 것 없음)과 어긋난다.
- 코어가 아니라 std에 두면 이번에 만든 구조를 바로 쓰는 첫 사례가 된다.

대안: `ToInt(str) -> int | Fail` 중복 정의. 짧지만 위 이유로 권하지 않는다. 모듈 이름은 `std.text` 대신 `std.conv`도 가능하다.

엄격한 형식(공백 불허)은 "예외를 최대한 줄인다"는 소유자 원칙에 맞춘 것이다. 입력 줄 끝의 공백 때문에 실패하는 일이 생기므로, 공백을 떼는 `Trim`이 곧 필요해질 것이다. 이번 범위에 넣을지는 확인 필요.

## 10. 오류와 테스트

- 새 사용자 오류 코드는 없다. 외부 함수 호출 오류는 사용자 함수와 같은 코드(T0004 인자 개수 등)를 낸다. 지금 `ReadFile` 전용 문구 `'ReadFile' takes 1 argument`는 사용자 함수 문구 `'fs.ReadFile' takes ...`로 바뀔 수 있다. 골든 테스트에서 확인한다.
- 시그니처 줄이 잘못되면 bbnc 내부 오류다. 단위 테스트가 모든 모듈의 시그니처를 읽고, 시그니처마다 C 함수가 있는지(이름 짝) 확인한다. 사용자에게는 나타날 수 없다.
- 생성 C 검사: `use` 하지 않은 모듈의 C가 들어가지 않는지 골든으로 본다.
- run 테스트: ReadLine(입력 파일로: 여러 줄, 마지막 줄 줄바꿈 없음, CRLF, 빈 입력, 한글), ParseInt/ParseFloat 경계값.
- 지금처럼 debug/asan/release 프리셋과 `-Wall -Wextra -Werror`로 생성 C를 컴파일한다. Windows 콘솔 입력은 CI에서 볼 수 없다 (파이프만 가능). 콘솔 경로는 실기 확인 항목으로 남긴다.

## 11. 순서

1. std 표 + 시그니처 입구 + 외부 함수 선언 (`fs.ReadFile`을 옮겨서 동작이 같은지 확인. 사용자에게 보이는 변화 없음)
2. 필요한 모듈만 생성 C에 넣기
3. `io.ReadLine`
4. `std.text`의 ParseInt, ParseFloat (확인되면)
5. 버전 0.0.3-alpha.1

## 12. 확인할 것

1. ReadLine: EOF를 Fail로 보는 것, 줄 끝 처리, 이름 `ReadLine` (8절).
2. 문자열→숫자: `std.text { ParseInt, ParseFloat }` 별도 이름 (9절). 반환 타입 `int`(= `i64`).
3. `Trim`을 이번에 넣을지.
4. Fail 이유를 읽는 방법은 이번 범위 밖으로 둘지 (권장: 밖. 따로 설계).

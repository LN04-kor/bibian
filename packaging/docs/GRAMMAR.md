# bibian 문법

bibian은 **비용이 코드에 그대로 보이는** 언어입니다. 복사는 `=`, 이동은 `<-`로 쓰고, 메모리는 블록이 끝나는 `}`에서 해제됩니다. 숨은 복사, 숨은 할당, 가비지 컬렉터가 없습니다.
C를 아는 사람이 설명 없이 읽을 수 있게 만들었습니다.

이 문서의 예제는 모두 테스트가 실제로 컴파일하고 실행해 봅니다. 출력이 함께 있는 예제는 그 출력이 그대로 나옵니다.

> 사전 출시(pre-release) 단계입니다. 문법은 바뀔 수 있습니다.

## 목차

1. [한눈에 보기](#1-한눈에-보기)
2. [파일과 문장](#2-파일과-문장)
3. [타입과 값](#3-타입과-값)
4. [변수와 연산자](#4-변수와-연산자)
5. [변환](#5-변환)
6. [제어 흐름](#6-제어-흐름)
7. [함수](#7-함수)
8. [배열과 문자열](#8-배열과-문자열)
9. [구조체와 메서드](#9-구조체와-메서드)
10. [enum과 match](#10-enum과-match)
11. [복사와 이동, 해제](#11-복사와-이동-해제)
12. [함수 인자: 빌림과 이동](#12-함수-인자-빌림과-이동)
13. [실패 처리](#13-실패-처리)
14. [표준 라이브러리](#14-표준-라이브러리)
15. [내 라이브러리: 파일 나누기](#15-내-라이브러리-파일-나누기)
16. [실행 중 오류](#16-실행-중-오류)
17. [없는 것](#17-없는-것)
18. [문법 요약](#18-문법-요약)

## 1. 한눈에 보기

```bbn
use std::io

struct Student {
    str name
    int[] scores

    mut void AddScore(int s) {
        scores.Push(s)
    }

    int Total() {
        int sum = 0
        loop range(int i = 0 until scores.Len()) {
            sum = sum + scores[i]
        }
        return sum
    }
}

void Main() {
    Student kim = Student{name: "Kim", scores: []}
    kim.AddScore(90)
    kim.AddScore(85)

    Student copy = kim          // '=' 은 복사: copy와 kim은 따로 움직인다
    copy.AddScore(70)

    Student moved <- kim        // '<-' 는 이동: 이제 kim은 쓸 수 없다
    io::PrintLn(moved.name, " ", moved.Total(), " ", copy.Total())
}                               // moved, copy가 여기서 해제된다
```

```output
Kim 175 245
```

## 2. 파일과 문장

- 소스 파일은 UTF-8 일반 텍스트이고 확장자는 `.bbn`입니다.
- 프로그램은 `void Main()`에서 시작합니다. 종료 코드를 돌려주려면 `int Main()`으로 쓰고 0~255를 `return`합니다(범위 밖이면 실행 중 오류).
- **세미콜론이 없습니다.** 줄바꿈이 문장을 끝냅니다.
- 줄이 연산자, `(`, `[`, `,`, `<-`로 끝나면 다음 줄로 이어집니다. 그래서 긴 식은 연산자 뒤에서 줄을 바꿉니다.
- `else`는 `}`와 같은 줄에 씁니다.
- 주석은 `//`부터 줄 끝까지입니다.
- 이름은 영문, 숫자, `_`로 씁니다. 관례: 함수·메서드·구조체는 `PascalCase`, 변수·필드는 `camelCase`.
- `use`는 파일 맨 위에 씁니다.

```bbn
use std::io

void Main() {
    int total = 1 +
        2 +
        3
    io::PrintLn(total)   // 6
}
```

```output
6
```

## 3. 타입과 값

| 타입 | 뜻 | 값의 예 |
|---|---|---|
| `int` | 64비트 부호 있는 정수 (`i64`와 같은 타입) | `0`, `-3`, `1_000_000`, `0xFF`, `0b1010` |
| `i8` `i16` `i32` `i64` | 부호 있는 정수 | |
| `u8` `u16` `u32` `u64` | 부호 없는 정수 | `'A'` (문자 하나 = `u8`) |
| `float` | 64비트 실수 | `1.0`, `0.5` |
| `bool` | 참/거짓 | `true`, `false` |
| `str` | UTF-8 문자열 (메모리를 소유) | `"hello"` |
| `T[]` | 늘어나는 배열 (메모리를 소유) | `[1, 2, 3]`, `[]` |
| 구조체 | 직접 만든 타입 | `Point{x: 1, y: 2}` |

- 문자열과 문자의 이스케이프: `\n`, `\t`, `\r`, `\\`, `\'`, `\"`, `\0`.
- 숫자 안의 `_`는 숫자 사이에만 쓸 수 있습니다.
- 정수는 16진수 `0xFF`(`0`-`9`, `a`-`f`, 대소문자 모두), 2진수 `0b1010`으로도 씁니다. 8진수는 없습니다.
- **정수 리터럴은 실수 자리에 쓸 수 없습니다.** `float f = 1`은 오류이고 `1.0`으로 씁니다.
- 지수 표기(`1e3`)는 없습니다.

## 4. 변수와 연산자

변수는 C처럼 `타입 이름 = 값`으로 선언합니다. **타입 추론은 없습니다.** 선언할 때 반드시 값을 줍니다.

```bbn
use std::io

void Main() {
    int a = 7
    int b = 2
    float f = 2.5
    bool ok = a > b && !(b == 0)
    a = a + 1
    io::PrintLn(a / b, " ", a % b, " ", -7 / 2, " ", f * 2.0, " ", ok)
}
```

```output
4 0 -3 5.0 true
```

| 우선순위 (낮음 → 높음) | 연산자 |
|---|---|
| 1 | `\|\|` |
| 2 | `&&` |
| 3 | `==` `!=` |
| 4 | `<` `<=` `>` `>=` |
| 5 | `+` `-` `\|` `^` |
| 6 | `*` `/` `%` `<<` `>>` `&` |
| 단항 | `-` `!` `~` |

- 정수 `/`와 `%`는 C처럼 0 쪽으로 버립니다.
- **모든 정수 연산은 넘침을 검사합니다.** 넘치거나 0으로 나누면 프로그램이 위치를 알려 주고 멈춥니다 ([16절](#16-실행-중-오류)). `run`과 `build`, 최적화 수준과 상관없이 언제나 검사하며 끌 수 없습니다.
- 크기가 다른 정수끼리, 정수와 실수끼리는 섞어 쓸 수 없습니다. 변환 함수로 맞춥니다.
- `str`은 `==`, `!=`로 비교합니다. `+`로 이어 붙이는 기능은 없고, `s.Append(t)`를 씁니다 ([8절](#8-배열과-문자열)).
- 복합 대입(`+=`), 증감(`++`)은 없습니다. `a = a + 1`로 씁니다.

### `Min`, `Max`, `Abs`, `Clamp`

`use` 없이 쓰는 내장 함수입니다.

```bbn
use std::io

void Main() {
    i32 a = -5
    io::PrintLn(Min(a, 3), " ", Max(a, 3), " ", Abs(a), " ", Abs(-2.5))
    io::PrintLn(Clamp(a, 0, 10), " ", Clamp(15, 0, 10), " ", Clamp(0.5, 0.0, 1.0))
}
```

```output
-5 3 5 2.5
0 10 0.5
```

- `Min(a, b)`, `Max(a, b)`는 같은 숫자 타입 둘을 받고 그 타입을 돌려줍니다. 정수 리터럴은 다른 쪽 타입을 따릅니다.
- `Abs(x)`는 부호 있는 정수와 `float`만 받습니다. `Abs(-128)`을 `i8`에서 하는 것처럼 결과가 타입을 넘으면 실행 중 오류입니다.
- `Clamp(x, lo, hi)`는 `x`를 `lo`와 `hi` 사이로 맞춥니다. 셋은 같은 숫자 타입이고, 정수 리터럴은 다른 인자의 타입을 따릅니다. `lo > hi`이면 실행 중 오류입니다.

### 비트 연산

`&`(그리고), `|`(또는), `^`(배타적 또는), `~`(뒤집기), `<<`, `>>`(밀기)는 **정수에만** 씁니다. `bool`에는 `&&`, `||`, `!=`, `!`를 씁니다.

```bbn
use std::io

void Main() {
    u8 flags = 0b1010
    io::PrintLn(flags & 0b0010, " ", flags | 1, " ", flags ^ 0xF, " ", ~flags)
    io::PrintLn(1 << 4, " ", 0xF0 >> 4, " ", -16 >> 2)
    io::PrintLn(flags & 1 == 0)
}
```

```output
2 11 5 245
16 15 -4
true
```

- 우선순위는 Go와 같습니다. `&`, `<<`, `>>`는 `*`와 같은 자리, `|`, `^`는 `+`와 같은 자리입니다. 그래서 C와 달리 `flags & 1 == 0`이 `(flags & 1) == 0`으로 읽힙니다.
- `&`, `|`, `^`의 양쪽은 같은 타입이어야 합니다.
- `<<`, `>>`의 결과는 왼쪽 타입입니다. 미는 횟수(오른쪽)는 어떤 정수 타입이든 됩니다.
- 미는 횟수는 0 이상, 타입의 비트 수 미만이어야 합니다(`int`는 0~63, `u8`은 0~7). 벗어나면 실행 중 오류로 멈춥니다. 범위 안에서 밀려 나간 비트는 버립니다(`u8` `0xF0 << 4`는 `0`). 이것은 넘침 오류가 아닙니다.
- 부호 있는 정수의 `>>`는 부호 비트를 채웁니다(`-16 >> 2`는 `-4`).

### 상수 `const`

이름 붙은 고정 값은 파일 맨 바깥에 `const 타입 이름 = 값`으로 씁니다. 값은 **컴파일할 때 계산**하므로 실행 비용이 없습니다.

```bbn
use std::io

const int MAX = 100
const int HALF = MAX / 2
const float RATE = 0.25
const str TITLE = "report"

void Main() {
    io::PrintLn(TITLE, " ", HALF, " ", ToType(MAX, float) * RATE)
}
```

```output
report 50 25.0
```

- 타입은 숫자, `bool`, `str`, enum만 됩니다. 배열과 구조체는 상수가 될 수 없습니다.
- 값에는 리터럴, 다른 상수, enum 값, 연산자만 씁니다. 함수 호출(`ToType` 포함)은 안 됩니다. 선언 순서는 상관없습니다.
- 계산이 넘치거나 0으로 나누면 컴파일 오류입니다 (T0036).
- 상수에는 대입할 수 없고 `<-`로 옮길 수도 없습니다. 리터럴처럼 씁니다.
- 함수 안에는 `const`를 쓸 수 없습니다. 바꿀 수 있는 전역 변수는 없습니다.
- 다른 파일에서는 `pub const`로 공개하고 `geo::MAX`처럼 씁니다.

## 5. 변환

암묵 변환은 없습니다. 변환은 `ToType(값, 타입)` 하나로만 합니다. 두 번째 인자 자리에는 값이 아니라 타입 이름을 씁니다.

| 쓰는 법 | 받는 것 | 결과 |
|---|---|---|
| `ToType(x, int)` | 정수, 실수(소수점 아래 버림), enum(순서 번호) | `int` |
| `ToType(x, float)` | 정수, 실수 | `float` |
| `ToType(x, i8)` ~ `ToType(x, u64)` | 정수, 실수 | 그 타입 (범위를 넘으면 실행 중 오류) |
| `ToType(x, str)` | 정수, 실수, `bool` | `str` |
| `try ToType(s, 숫자 타입)` | `str` (숫자 해석) | 그 타입, 실패할 수 있음 (`\| Fail`) |

```bbn
use std::io

void Main() {
    int c = ToType(3.9, int)
    u8 d = ToType(200, u8)
    str s <- ToType(c + 1, str)
    io::PrintLn(c, " ", d, " ", s)
}
```

```output
3 200 4
```

- enum은 `ToType(c, int)`로 순서 번호만 얻습니다. 정수를 enum으로 바꾸는 방법은 없습니다.
- `bool`과 구조체로는 바꿀 수 없습니다. `str`을 `str`로 바꾸는 것도 오류입니다 (복사는 `str y = x`).
- `ToType(x, str)`의 결과는 새 메모리이므로 `<-`로 받습니다.

`float`는 소수점 아래 6자리까지 출력하고 끝의 0은 지웁니다 (`2.5`, `5.0`, `0.333333`).

### 문자열을 숫자로

문자열은 입력이나 파일처럼 바깥에서 온 데이터라서 숫자가 아닐 수 있습니다. 그래서 `str`을 숫자 타입으로 바꾸는 `ToType`만 `| Fail`처럼 실패할 수 있고, 반드시 `try`와 함께 씁니다 ([13절](#13-실패-처리)). `try` 없이 쓰면 컴파일 오류(T0010)입니다. 그 밖의 변환은 실패하지 않으므로 `try`를 붙이면 오류(T0011)입니다.

```bbn
use std::io

void Main() {
    int a = try ToType(" 42 ", int) or 0
    float b = try ToType("2.5", float) or 0.0
    u8 c = try ToType("300", u8) or 255
    io::PrintLn(a, " ", b, " ", c)

    int n = 0
    n = try ToType("12a", int) or (str why) {
        io::PrintLn(why)
    }
}
```

```output
42 2.5 255
cannot convert "12a" to 'int': not a decimal integer
```

받는 형식:

- 앞뒤의 스페이스와 탭은 무시합니다. 그 밖의 공백(줄바꿈 포함)이 있으면 실패합니다.
- 정수 타입: `[+|-]` 다음에 10진 숫자 하나 이상. `0x`, `0b`, `_` 구분, 소수점, 지수는 받지 않습니다 (`"1.5"`는 `int`로 실패, `float`로 바꾼 뒤 `ToType(x, int)`).
- `float`: `[+|-] 숫자 [. 숫자] [e|E [+|-] 숫자]` (`.5`, `5.`, `1e3` 가능). `inf`, `nan`은 받지 않습니다.
- 대상 타입의 범위를 넘으면 실패합니다 (`"256"` → `u8`, `"-1"` → `u32`, `"1e999"` → `float`). `"-0"`은 0입니다.
- 빈 문자열과 공백뿐인 문자열은 실패합니다.

실패 이유(`why`)는 `cannot convert "<글자>" to '<타입>': <까닭>` 꼴입니다. 까닭은 `not a decimal integer`, `not a decimal number`, `out of range (<최소> to <최대>)`(float는 `out of range`)이고, 빈 문자열이면 `cannot convert an empty string to '<타입>'`입니다. 글자는 40바이트가 넘으면 `...`로 줄입니다.

## 6. 제어 흐름

```bbn
use std::io

void Main() {
    int x = 3
    if (x > 3) {
        io::PrintLn("big")
    } else if (x == 3) {
        io::PrintLn("three")
    } else {
        io::PrintLn("small")
    }

    int i = 0
    loop (i < 5) {              // 조건이 참인 동안
        i = i + 1
        if (i == 2) {
            continue
        }
        if (i == 4) {
            break
        }
        io::Print(i, " ")
    }
    io::PrintLn("")

    loop range(int k = 0 until 3) {   // k = 0, 1, 2
        io::Print(k, " ")
    }
    io::PrintLn("")
}
```

```output
three
1 3 
0 1 2 
```

- 조건에는 괄호가 필요하고, 본문에는 중괄호가 필요합니다.
- `loop range(int k = a until b)`는 `a`부터 `b - 1`까지 돕니다. `until`은 끝을 포함하지 않습니다.
  - 반복 변수의 타입은 생략하지 않습니다.
  - 시작 값과 끝 값은 반복 전에 한 번만 계산합니다.
  - 반복 변수는 읽기 전용입니다.
  - 배열을 만들지 않으므로 할당이 없습니다.
- 무한 반복은 `loop (true) { }`이고, `break`로 나옵니다.

## 7. 함수

```bbn
use std::io

int Add(int a, int b) {
    return a + b
}

void Greet(str name) {
    io::PrintLn("hi ", name)
}

void Main() {
    Greet("bibian")
    io::PrintLn(Add(2, 3))
}
```

```output
hi bibian
5
```

- 형태는 `반환타입 이름(매개변수) { }`이고, 반환이 없으면 `void`입니다.
- 함수는 파일 안 어디에 있어도 부를 수 있습니다. 선언 순서는 상관없습니다.
- 값을 돌려주는 함수는 모든 경로에서 `return`해야 합니다.
- **매개변수는 읽기 전용입니다**(`int`도). 바꾸려면 지역 변수에 복사하거나, 부른 쪽의 값을 바꿀 때는 `mut T x`로 받습니다. 자세한 규칙은 [12절](#12-함수-인자-빌림과-이동)에 있습니다.
- `Main`은 `void Main()`, `int Main()`(돌려준 값이 종료 코드, 0~255), 또는 그 둘에 `| Fail`을 붙인 형태입니다.

## 8. 배열과 문자열

```bbn
use std::io

void Main() {
    int[] xs = [3, 1, 4]
    xs.Push(1)
    xs[0] = 9
    io::PrintLn(xs.Len(), " ", xs[0], " ", xs[3])
    int last = xs.Pop()
    xs.RemoveAt(0)
    io::PrintLn(last, " ", xs.Len(), " ", xs[0])
    xs.Insert(0, 7)
    xs.Reverse()
    io::PrintLn(xs[0], " ", xs.Contains(7), " ", xs.IndexOf(7))
    xs.Resize(5, 0)
    io::PrintLn(xs.Len(), " ", xs[4])
    xs.Clear()

    str s = "hello"
    io::PrintLn(s.ByteLen(), " ", s.ByteAt(0))
    s.Append(", world ")
    s.Append(xs.Len())
    s.AppendByte('!')
    io::PrintLn(s)
}
```

```output
4 9 1
1 2 1
4 true 2
5 0
5 104
hello, world 0!
```

| 무엇 | 뜻 |
|---|---|
| `xs.Len()` | 원소 개수 |
| `xs.Push(v)` | 끝에 추가 (필요하면 메모리를 늘립니다) |
| `xs[i]` | `i`번째 원소. 범위를 벗어나면 실행 중 오류 |
| `xs.Sort()` | 오름차순으로 정렬합니다. 숫자와 `str` 배열만 됩니다 (`str`은 바이트 순서, `float`의 NaN은 맨 뒤). 그 자리에서 정렬하며 **메모리를 더 할당하지 않고**, 최악에도 O(n log n)입니다. **안정 정렬이 아닙니다**: 같은 값끼리의 원래 순서는 지켜지지 않습니다 |
| `xs.Pop()` | 끝 원소를 꺼내 돌려줍니다 (O(1)). 소유 값이면 `<-`로 받습니다. 빈 배열이면 실행 중 오류 |
| `xs.RemoveAt(i)` | `i`번째 원소를 빼고 뒤 원소를 한 칸씩 당깁니다 (순서 유지, 뒤 원소 수만큼 비용). 빠진 원소는 그 자리에서 해제됩니다. 범위 밖이면 실행 중 오류 |
| `xs.Insert(i, v)` | `i`번째 자리(0부터 `Len()`까지)에 넣고 뒤 원소를 한 칸씩 밉니다 (뒤 원소 수만큼 비용). 소유 값은 `Push`처럼 `<-`로 넘깁니다. 범위 밖이면 실행 중 오류 |
| `xs.Clear()` | 원소를 모두 해제하고 길이를 0으로 만듭니다. 잡아 둔 메모리는 그대로 둡니다 |
| `xs.Resize(n, v)` | 길이를 `n`으로 바꿉니다. 늘어난 칸은 `v`의 복사로 채우고, 줄어든 칸은 해제합니다. `v`는 빌리기만 합니다. `n`이 음수면 실행 중 오류 |
| `xs.Reverse()` | 순서를 그 자리에서 뒤집습니다 |
| `xs.Contains(v)` | `v`와 같은(`==`) 원소가 있으면 `true` (앞에서부터 찾음). 숫자, `bool`, `str`, enum 배열만 됩니다 |
| `xs.IndexOf(v)` | `v`와 같은 첫 원소의 위치. 없으면 실행 중 오류이므로 `Contains`로 먼저 확인합니다 |
| `s.ByteLen()` | 바이트 수 (한글 한 글자는 3바이트) |
| `s.ByteAt(i)` | `i`번째 바이트 (`u8`) |
| `s.Append(t)` | `s` 끝에 `t`를 붙입니다 (필요하면 메모리를 늘립니다). `t`는 빌리기만 합니다. `t`가 정수면 10진 숫자를 임시 문자열 없이 붙입니다 |
| `s.AppendByte(b)` | `s` 끝에 바이트 `b`(`u8`) 하나를 붙입니다. `'#'` 같은 문자 리터럴이 `u8`입니다 |

- 문자열을 잇는 `+`는 없습니다. 식마다 새 메모리를 할당하는 비용이 숨기 때문입니다. `s.Append(t)`로 한 변수에 붙여 나갑니다. 정수는 `s.Append(n)`으로 바로 붙입니다. `u8`은 문자와 헷갈리므로 받지 않습니다(`AppendByte` 또는 `ToType(b, int)`). `float`는 자릿수를 정해야 하므로 `text::FormatFloat`나 `ToType(x, str)`로 바꿔 붙입니다.
- `Push`, `Sort`, `Pop`, `RemoveAt`, `Insert`, `Clear`, `Resize`, `Reverse`, `Append`, `AppendByte`는 부르는 값을 바꾸므로 변수, 필드, 원소에만 씁니다. 빌린 매개변수에는 쓸 수 없습니다.

- 빈 배열 `[]`은 선언된 타입에서 원소 타입을 압니다 (`int[] e = []`).
- 배열 안에 배열(`int[][]`), 구조체 배열(`Point[]`) 모두 쓸 수 있습니다.

## 9. 구조체와 메서드

```bbn
use std::io

struct Point {
    int x
    int y

    int Sum() {
        return x + y            // 자기 필드는 이름만으로
    }

    mut void Move(int dx) {     // 필드를 바꾸는 메서드는 'mut'
        x = x + dx
    }
}

void Main() {
    Point p = Point{x: 1, y: 2}
    p.Move(5)
    io::PrintLn(p.x, " ", p.Sum())
}
```

```output
6 8
```

- 필드는 한 줄에 하나, `타입 이름`으로 씁니다. 메서드는 구조체 안에 씁니다.
- 구조체 값은 `이름{필드: 값, ...}`으로 만들고, 모든 필드를 한 번씩 줘야 합니다.
- 필드와 메서드는 `.`으로 씁니다. 메서드 안에서는 자기 필드와 다른 메서드를 이름만으로 부릅니다.
- 필드를 바꿀 수 있는 것은 `mut` 메서드뿐입니다.
- 구조체가 자기 자신을 직접 담을 수는 없습니다. 배열로 담습니다(`Node[] children`).

**Drop: 해제될 때 할 일**

```bbn
use std::io

struct Handle {
    str name

    mut void Drop() {
        io::PrintLn("close ", name)
    }
}

void Main() {
    Handle a = Handle{name: "a"}
    if (true) {
        Handle b = Handle{name: "b"}
    }                           // b가 여기서 해제된다
    io::PrintLn("end")
}                               // a가 여기서 해제된다
```

```output
close b
end
close a
```

`mut void Drop()`이 있는 구조체는 해제될 때 `Drop`이 불립니다. 이런 값은 `=`로 복사할 수 없고 `<-`로만 옮깁니다.

## 10. enum과 match

`enum`은 이름 붙은 값 몇 개 중 하나를 고르는 타입입니다. 값은 `타입이름.값`으로 씁니다. `match`는 enum 값(또는 정수 값)에 따라 갈래 하나를 실행합니다.

```bbn
use std::io

enum Light { Red, Yellow, Green }

int Wait(Light l) {
    match (l) {
        Red { return 30 }
        Yellow, Green { return 0 }    // 여러 값을 한 갈래로
    }
}

void Main() {
    Light now = Light.Yellow
    io::PrintLn(now, " ", ToType(now, int), " ", Wait(now))
    if (now != Light.Red) {
        io::PrintLn("go")
    }
    match (now) {
        Red { io::PrintLn("stop") }
        else { io::PrintLn("not red") }
    }
}
```

```output
Yellow 1 0
go
not red
```

- **`match`는 모든 값을 다뤄야 합니다.** 빠진 값이 있으면 컴파일 오류(T0033)입니다. 그래서 enum에 값을 더하면, 그 값을 다루지 않는 곳을 컴파일러가 모두 찾아 줍니다.
- `else { }`는 나머지 값을 모두 받습니다. 맨 끝에 하나만 쓸 수 있습니다. `else`를 쓰면 나중에 값을 더해도 컴파일러가 알려 주지 않습니다.
- 갈래 안에는 값 이름만 씁니다(`Red`). 어느 enum인지는 `match (…)`의 값이 정합니다.
- 한 갈래만 실행되고 다음 갈래로 넘어가지 않습니다. 갈래 안의 `break`, `continue`는 바깥 `loop`에 걸립니다.
- `match`는 문장입니다. 값을 돌려주지 않습니다. enum 값과 정수 값(`int`, `u8`, `i8`…`u64`)만 받습니다. `str`, `float`, `bool`은 `if`로 나눕니다.
- enum 값은 `==`, `!=`로만 비교합니다. `ToType(x, int)`는 선언 순서 번호(0부터)를 줍니다. 번호를 enum으로 바꾸는 변환은 없습니다.
- `PrintLn`은 값 이름을 출력합니다. enum 값은 메모리를 소유하지 않으므로 `=`로 자유롭게 복사합니다.
- 다른 파일의 enum은 `pub enum`으로 공개하고 `geo::Shape.Circle`처럼 씁니다 ([15절](#15-내-라이브러리-파일-나누기)).

**정수 `match`.** 정수와 `u8` 값도 `match`로 나눌 수 있습니다. 갈래 값은 숫자, `'w'` 같은 문자, `const`(다른 파일은 `geo::MAX`)만 씁니다. C의 `switch`로 그대로 옮겨지므로 갈래가 많아도 비교를 하나씩 하지 않습니다.

```bbn
use std::io

str Key(u8 key) {
    match (key) {
        'w' { return "north" }
        'a', 'd' { return "side" }
        else { return "unknown" }
    }
}

void Main() {
    io::PrintLn(Key('w'), " ", Key('d'), " ", Key('x'))
}
```

```output
north side unknown
```

- 정수는 모든 값을 늘어놓을 수 없으므로 **`else`가 반드시 있어야 합니다**(T0038).
- 갈래 값은 컴파일할 때 정해지는 값이어야 합니다. 변수는 쓸 수 없습니다(T0039). 같은 값을 두 번 쓰면 T0032입니다.

## 11. 복사와 이동, 해제

bibian에서 메모리를 소유하는 값은 `str`, 배열, 그리고 그것들을 담은 구조체입니다.

| 표기 | 뜻 |
|---|---|
| `b = a` | **복사.** 문자열·배열은 내용까지 새로 만듭니다(깊은 복사). 이후 `a`와 `b`는 따로 움직입니다. |
| `b <- a` | **이동.** 복사 없이 넘깁니다. 이후 `a`는 비어 있고, 다시 대입하기 전에는 쓸 수 없습니다(컴파일 오류). |
| `}` | 블록에서 선언한 소유 값은 블록 끝에서 해제됩니다 (선언의 역순). |
| `free(a)` | 블록 끝보다 먼저 해제합니다. 이후 `a`는 비어 있습니다. |

```bbn
use std::io

void Main() {
    int[] a = [1, 2]
    int[] b = a          // 복사
    b.Push(3)
    int[] c <- a         // 이동: 이제 a는 쓸 수 없다
    io::PrintLn(b.Len(), " ", c.Len())
    a = [7]              // 새 값을 넣으면 다시 쓸 수 있다
    io::PrintLn(a[0])
}
```

```output
3 2
7
```

규칙:
- **새 소유 값을 돌려주는 함수의 결과는 `<-`로 받습니다**: `str s <- ToType(1, str)`. 메모리를 새로 받는다는 표시입니다.
- 지역 변수를 `return`하면 자동으로 이동합니다.
- 필드나 배열 원소 하나만 따로 이동할 수는 없습니다. 값 전체를 옮깁니다.
- 소유 값을 담은 변수를 구조체 리터럴, 배열 리터럴, `Push`에 넣을 때는 `<-`를 씁니다: `P{name: <-n}`, `[<-a]`, `xs.Push(<-v)`. 리터럴이나 호출 결과는 표시 없이 넣습니다.
- 한 번도 바꾸지 않는 깊은 복사는 경고(W0001)가 납니다. 복사 없이 원래 값을 직접 쓰면 됩니다.
- `bbnc copies 파일.bbn`은 파일의 모든 깊은 복사와 이동 위치를 보여 줍니다.

## 12. 함수 인자: 빌림과 이동

| 선언 | 호출 | 뜻 |
|---|---|---|
| `void F(T x)` | `F(a)` | **빌림.** 복사가 없고 `a`는 그대로입니다. `x`는 읽기만 합니다. |
| `void F(T x <-)` | `F(<-a)` | **이동.** 소유권이 함수로 넘어가고 이후 `a`는 비어 있습니다. |
| `void F(mut T x)` | `F(mut a)` | **바꿈.** 복사가 없고 함수가 `a`를 그 자리에서 바꿉니다. 주인은 여전히 부른 쪽입니다. |

```bbn
use std::io

int[] AddOne(int[] xs <-) {
    xs.Push(1)
    return xs
}

int Count(int[] xs) {
    return xs.Len()
}

void Main() {
    int[] list = []
    list <- AddOne(<-list)      // 넘기고 돌려받는다
    list <- AddOne(<-list)
    io::PrintLn(Count(list))    // 빌려준다: 복사 없음
}
```

```output
2
```

- 빌린 값은 바꾸거나, 저장하거나, 돌려주거나, 다시 이동할 수 없습니다.
- 선언과 호출의 표시가 다르면 오류입니다. 함수가 값을 가져가는지 호출 자리에서 보입니다.
- 함수가 부른 쪽의 값을 바꿔야 하면 `mut` 매개변수를 씁니다. 호출에도 `mut`을 써서 바뀌는 값이 호출 자리에서 보입니다.

```bbn
use std::io

void Hurt(mut int[] hp, int i, int dmg) {
    hp[i] = Max(0, hp[i] - dmg)
}

void Main() {
    int[] hp = [5, 3]
    Hurt(mut hp, 1, 2)
    io::PrintLn(hp[0], " ", hp[1])
}
```

```output
5 1
```

- `mut` 매개변수는 바꾸거나 다시 대입할 수 있지만, 옮기거나(`<-`) 해제하거나 그대로 돌려줄 수는 없습니다. 부른 쪽이 주인이기 때문입니다.
- `mut`으로 넘긴 값에는 그 호출에서 다른 길로 닿을 수 없습니다. `F(mut a, a)`, `F(mut xs[0], xs[1])`처럼 같은 변수를 함께 넘기면 오류(O0025)입니다. 그래서 함수 안에서 바꾸는 값을 다른 인자가 몰래 보는 일이 없습니다.
- `mut`으로 넘길 수 있는 것은 변수, 필드, 원소입니다. 리터럴, 호출 결과, `const`는 넘길 수 없습니다.
- `mut` 인자를 바꾼 뒤 `Fail`을 돌려주면 바뀐 내용은 그대로 남습니다.
- 필드나 원소를 그대로 `return`하면 숨은 복사가 되므로 오류입니다. `T c = x.f` 뒤 `return c`로 씁니다.

## 13. 실패 처리

실패할 수 있는 함수는 반환 타입에 `| Fail`을 붙이고, `Fail("이유")`를 돌려줍니다. 예외(exception)는 없습니다.

```bbn
use std::io

int | Fail Half(int n) {
    if (n % 2 != 0) {
        return Fail("odd number")
    }
    return n / 2
}

int | Fail Quarter(int n) {
    int h = try Half(n)          // 실패하면 그대로 위로 전달
    return try Half(h)
}

void Main() {
    int a = try Half(7) or 0     // 실패하면 기본값
    int b = 0
    b = try Quarter(6) or {      // 실패하면 블록 실행 (b는 그대로)
        io::PrintLn("Quarter failed")
    }
    io::PrintLn(a, " ", b)
}
```

```output
Quarter failed
0 0
```

| 표기 | 뜻 |
|---|---|
| `try F()` | 실패를 위로 전달합니다. `\| Fail` 함수 안에서만 씁니다. |
| `try F() or 값` | 실패하면 그 값을 씁니다. |
| `try F() or { ... }` | 실패하면 블록을 실행합니다. 대입은 건너뜁니다. 선언에서는 블록이 반드시 빠져나가야 합니다. |
| `try F() or (str why) { ... }` | 위와 같고, 블록 안에서 실패 이유를 `why`로 읽습니다. |

실패 이유가 필요하면 `or (str 이름) { }`으로 받습니다.

```bbn
use std::fs
use std::io

void Main() {
    str text = ""
    text <- try fs::ReadFile("settings.txt") or (str why) {
        io::PrintLn("설정을 읽지 못했습니다: ", why)
    }
}
```

```output
설정을 읽지 못했습니다: no such file 'settings.txt'
```

- `why`는 그 블록 안에서만 쓰는 `str` 변수입니다. 블록이 끝나면 해제됩니다. 오래 두려면 `saved <- why`처럼 옮깁니다.
- 타입은 `str`만 씁니다. 이유를 읽는 형태는 블록에서만 쓰고, `or 값` 형태에는 없습니다.

**선언에서 쓰기.** 새 변수를 선언하면서 `or { }`를 쓰려면 블록이 반드시 빠져나가야 합니다(`return`, `break`, `continue`, `os::Exit`). 실패하면 변수가 만들어지지 않으므로 값이 없는 변수가 생기지 않습니다. 블록이 끝까지 흘러갈 수 있으면 컴파일 오류입니다(T0037).

```bbn
use std::io

int Parse(str s) {
    int n = try ToType(s, int) or (str why) {
        io::PrintLn("숫자가 아닙니다: ", s)
        return -1
    }
    return n * 2
}

void Main() {
    io::PrintLn(Parse("21"))
    io::PrintLn(Parse("x"))
}
```

```output
42
숫자가 아닙니다: x
-1
```

- `| Fail` 함수를 부를 때는 언제나 `try`를 씁니다. 식 하나에 `try`는 하나만 쓸 수 있습니다.
- 문자열을 숫자로 바꾸는 `ToType(s, int)`도 실패할 수 있는 호출이라 같은 규칙을 따릅니다: `try ToType(s, int) or (str why) { }`.
- `void | Fail Main()`이 실패하면 프로그램은 `error: <이유>`를 출력하고 종료 코드 1로 끝납니다.
- 이동으로 받은 인자를 바꾼 뒤에는 `Fail`을 돌려줄 수 없습니다(O0020).

**언제 `| Fail`이고 언제 실행 중 오류인가.** bibian의 모든 함수(표준 라이브러리 포함)는 이 기준을 따릅니다.

| 경우 | 처리 | 예 |
|---|---|---|
| 컴파일러가 미리 알 수 있는 잘못 | 컴파일 오류 | 타입이 다름, 상수 계산 넘침 |
| 부르는 쪽이 미리 막을 수 있는 잘못 | 실행 중 오류로 멈춤 ([16절](#16-실행-중-오류)) | 범위 밖 위치, 정수 넘침, 0으로 나누기, 입력이 끝났는데 읽기 |
| 프로그램이 막을 수 없는 바깥 사정 (운영체제, 바깥에서 온 데이터) | `\| Fail`로 돌려줌 | 파일 없음, 권한 없음, 숫자가 아닌 문자열의 `ToType` |

- 실행 중 오류를 미리 피할 수 있도록 확인용 `bool` 함수를 함께 둡니다 (`io::AtEnd()`).
- 찾지 못함을 `-1` 같은 특별한 값으로 알리지 않습니다.
- 그래서 `try`가 보이는 곳은 바깥 사정 때문에 실제로 실패할 수 있는 곳뿐입니다. 그래서 실패한 호출은 넘긴 값을 망가뜨리지 않습니다.

## 14. 표준 라이브러리

자동으로 들어오는 것은 없습니다. 쓸 라이브러리를 `use`로 적고, 함수는 `라이브러리::함수(...)`로 부릅니다.

```bbn
use std::io                // std::io 전체
use std::text { Split }    // std::text 중 Split만

void Main() {
    str[] parts <- text::Split("a,b,,c", ",")
    io::PrintLn(parts.Len(), " ", parts[2])
}
```

```output
3 c
```

| 라이브러리 | 함수 | 뜻 |
|---|---|---|
| `std::io` | `Print(...)`, `PrintLn(...)` | 값을 출력합니다 (인자 개수 자유, 사이에 아무것도 넣지 않음). `PrintLn`은 끝에 줄을 바꿉니다. |
| `std::io` | `str Scan()` | 엔터까지 한 줄을 읽습니다 (줄바꿈 문자는 빠짐). 입력이 끝났으면 실행 중 오류. |
| `std::io` | `bool AtEnd()` | 더 읽을 줄이 없으면 `true`. 다음 줄을 미리 읽어 두고 다음 `Scan`이 그 줄을 돌려줍니다 (입력을 기다릴 수 있음). |
| `std::io` | `str ReadAll()` | 남은 입력 전부를 받은 그대로 돌려줍니다 (줄바꿈 포함). 끝이면 `""`. 그 뒤로는 입력이 끝난 상태입니다 (`AtEnd()`는 `true`). |
| `std::io` | `EPrint(...)`, `EPrintLn(...)` | `Print`, `PrintLn`과 같지만 표준 오류로 씁니다. 순서가 섞이지 않게 표준 출력을 먼저 비웁니다. |
| `std::io` | `void Flush()` | 표준 출력에 모아 둔 것을 바로 내보냅니다. `Scan`, `AtEnd`, `ReadAll`, `EPrint`과 프로그램 끝은 저절로 비우므로, 줄바꿈 없이 진행 상황을 보여 줄 때만 씁니다. |
| `std::fs` | `str \| Fail ReadFile(str path)` | 파일 전체를 읽습니다. 없거나 읽을 수 없으면 실패. |
| `std::fs` | `void \| Fail WriteFile(str path, str data)` | 파일을 만들거나 덮어씁니다. 폴더가 없거나 쓸 수 없으면 실패. |
| `std::fs` | `u8[] \| Fail ReadBytes(str path)` | 파일 전체를 바이트 배열로 읽습니다 (텍스트로 보지 않음). 없거나 읽을 수 없으면 실패. |
| `std::fs` | `void \| Fail WriteBytes(str path, u8[] data)` | 바이트 배열로 파일을 만들거나 덮어씁니다. |
| `std::fs` | `void \| Fail AppendFile(str path, str data)` | 파일 끝에 붙입니다. 파일이 없으면 만듭니다. |
| `std::fs` | `void \| Fail Remove(str path)` | 파일이나 **빈** 폴더를 지웁니다. 없거나 폴더가 비어 있지 않으면 실패. |
| `std::fs` | `void \| Fail Rename(str from, str to)` | 이름을 바꾸거나 옮깁니다. `to`에 파일이 있으면 덮어씁니다. |
| `std::fs` | `void \| Fail MakeDir(str path)` | 폴더 하나를 만듭니다. 부모 폴더가 없거나 이미 있으면 실패. |
| `std::fs` | `str[] \| Fail ListDir(str path)` | 폴더 안의 이름들(`.`, `..` 빼고)을 바이트 순으로 돌려줍니다. 폴더가 아니거나 없으면 실패. |
| `std::text` | `str[] Split(str s, str sep)` | `sep`으로 나눕니다. 빈 조각은 버립니다. `sep`이 비어 있으면 실행 중 오류. |
| `std::text` | `str Join(str[] parts, str sep)` | 조각 사이에 `sep`을 넣어 잇습니다. |
| `std::text` | `bool Contains(str s, str part)` | `part`가 들어 있으면 `true`. |
| `std::text` | `int Find(str s, str part)` | `part`가 처음 나오는 바이트 위치. **없으면 실행 중 오류**이므로 먼저 `Contains`로 확인합니다. |
| `std::text` | `str Trim(str s)` | 앞뒤의 공백, 탭, 줄바꿈을 뗍니다. |
| `std::text` | `str Replace(str s, str old, str new)` | `old`를 모두 `new`로 바꿉니다. `old`가 비어 있으면 실행 중 오류. |
| `std::text` | `str Slice(str s, int from, int to)` | 바이트 위치 `from`부터 `to` 앞까지. 범위 밖이거나 글자(UTF-8) 중간을 자르면 실행 중 오류. |
| `std::text` | `bool ContainsFrom(str s, str part, int from)` | 바이트 위치 `from`부터 끝까지 `part`가 있으면 `true`. |
| `std::text` | `int FindFrom(str s, str part, int from)` | 바이트 위치 `from`부터 찾습니다. 없으면 실행 중 오류이므로, 없을 수 있으면 같은 인자로 `ContainsFrom`을 먼저 확인합니다. |
| `std::text` | `int FindLast(str s, str part)` | 마지막으로 나오는 바이트 위치. 없으면 실행 중 오류. |
| `std::text` | `int Count(str s, str part)` | 겹치지 않게 셉니다 (`"aaa"`에서 `"aa"`는 1). `part`가 비어 있으면 실행 중 오류. |
| `std::text` | `bool StartsWith(str s, str prefix)`, `bool EndsWith(str s, str suffix)` | 앞(뒤)이 같으면 `true`. |
| `std::text` | `str[] Fields(str s)` | 공백(스페이스, 탭, 줄바꿈)이 이어진 곳마다 나눕니다. 빈 조각은 없습니다. 입력 한 줄의 숫자들을 나눌 때 씁니다. |
| `std::text` | `str[] Lines(str s)` | `\n`마다 나누고 줄 끝 `\r`을 뗍니다. **빈 줄은 남깁니다** (`Split`과 다름). 마지막 `\n` 뒤에는 줄을 만들지 않습니다. |
| `std::text` | `str Repeat(str s, int n)` | `s`를 `n`번 잇습니다. `n`이 음수면 실행 중 오류. |
| `std::text` | `str ToUpper(str s)`, `str ToLower(str s)` | ASCII 글자만 바꿉니다 (한글 등은 그대로). |
| `std::text` | `str PadLeft(str s, int width)`, `str PadRight(str s, int width)` | 스페이스를 앞(뒤)에 붙여 `width` **글자**로 맞춥니다 (UTF-8 글자 수, 터미널에서 한글이 두 칸인 것은 따지지 않음). 이미 길면 그대로. 음수면 실행 중 오류. |
| `std::text` | `int CharLen(str s)` | UTF-8 글자 수 (`ByteLen`은 바이트 수). |
| `std::text` | `str FormatFloat(float x, int digits)` | 소수점 아래 `digits`(0~17)자리로 씁니다. 반올림은 C의 `printf`와 같습니다 (정확히 반이면 짝수 쪽: `2.5` → `"2"`). |
| `std::os` | `str[] Args()` | 명령줄 인자 (프로그램 이름은 빠짐). `bbnc run x.bbn a b`면 `["a", "b"]`. |
| `std::os` | `void Exit(int code)` | 프로그램을 바로 끝냅니다 (종료 코드 0~255). 출력만 비우고, **열린 블록의 해제와 `Drop`은 실행하지 않습니다**. 정상 종료는 `int Main()`의 `return`을 씁니다. `Exit` 뒤의 코드에는 도달하지 않으므로 `return`이 없어도 됩니다. |
| `std::rand` | `u64 Seed(int seed)` | 시드로 생성기 상태를 만듭니다. 같은 시드는 OS와 상관없이 언제나 같은 수열을 만듭니다. 상태는 내 변수이므로 수열을 여러 개 따로 둘 수 있습니다. |
| `std::rand` | `int Int(mut u64 state, int lo, int hi)` | `lo` 이상 `hi` **미만**의 정수 (`until`과 같은 반열림, 치우침 없음). 상태를 바꾸므로 `rand::Int(mut rng, 0, 6)`처럼 부릅니다. `hi <= lo`면 실행 중 오류. |
| `std::rand` | `float Float(mut u64 state)` | `0.0` 이상 `1.0` 미만. |
| `std::time` | `int NowMs()` | 어떤 시점부터 흐른 밀리초 (시계를 바꿔도 뒤로 가지 않음). 두 값의 차이로 걸린 시간을 잽니다. 날짜가 아닙니다. 실행마다 다르게 하려면 `u64 rng = rand::Seed(time::NowMs())`. |
| `std::time` | `void Sleep(int ms)` | `ms` 밀리초 이상 멈춥니다 (먼저 출력을 비움). 음수면 실행 중 오류. |
| `std::math` | `float Sqrt(float x)` | 제곱근. 음수면 실행 중 오류. |
| `std::math` | `float Pow(float x, float y)` | `x`의 `y` 제곱. 결과가 실수가 아니면(음수의 분수 제곱) 실행 중 오류. |

- 새 문자열이나 배열을 돌려주는 함수(`Join`, `Trim`, `Replace`, `Slice`, `Split`, `Fields`, `Lines`, `Repeat`, `ToUpper`, `ToLower`, `PadLeft`, `PadRight`, `FormatFloat`, `Args`, `ReadFile`, `ListDir`, `ReadAll`)의 결과는 `<-`로 받습니다.
- `ContainsFrom`과 `FindFrom`의 시작 위치는 `0`부터 `s.ByteLen()`까지입니다. 범위를 벗어나면 실행 중 오류입니다. `part`가 빈 문자열이면 해당 위치에서 찾은 것으로 봅니다.
- 찾을 때 "없음"을 `-1` 같은 값으로 알리지 않습니다. 비어 있지 않은 문자열의 겹치지 않는 위치를 모두 찾으려면 `ContainsFrom`을 확인하며 `FindFrom`을 부르고, 매번 찾은 위치에서 검색 문자열의 바이트 수만큼 전진합니다.
- `std::fs` 함수는 모두 `| Fail`입니다. 새 함수의 실패 이유는 `cannot remove 'a.txt': no such file or folder`처럼 동작, 경로, 까닭 순서입니다. 까닭은 `no such file or folder`, `permission denied or in use`, `already exists`, `folder is not empty`, `not a folder`, `is a folder`, `disk is full`, `system error` 중 하나입니다. 경로는 UTF-8이며 Windows에서도 한글 경로를 그대로 씁니다.
- 파일이 있는지 미리 묻는 함수(`Exists`)는 없습니다. 확인한 뒤 쓰기 전에 상태가 바뀔 수 있으므로, 바로 시도하고 `or (str why)`로 실패를 처리합니다.
- 문자열 위치는 모두 바이트 단위입니다 (`s.ByteLen()`, `s.ByteAt(i)`와 같음). 한글 한 글자는 3바이트입니다.
- `Min`, `Max`, `Abs`와 배열의 `Sort`는 `use` 없이 쓰는 내장입니다 ([4절](#4-변수와-연산자), [8절](#8-배열과-문자열)).

문자열 다루기:

```bbn
use std::io
use std::text

void Main() {
    str line = "  name = 세계  "
    str t <- text::Trim(line)
    if (text::Contains(t, "=")) {
        int at = text::Find(t, "=")
        str key <- text::Slice(t, 0, at)
        str value <- text::Slice(t, at + 1, t.ByteLen())
        str k <- text::Trim(key)
        str v <- text::Trim(value)
        io::PrintLn("[", k, "] [", v, "]")
    }
    str[] words <- text::Split("a b c", " ")
    str joined <- text::Join(words, "-")
    str fixed <- text::Replace(joined, "-", " + ")
    io::PrintLn(joined, " ", fixed)
}
```

```output
[name] [세계]
a-b-c a + b + c
```

입력 받기:

```bbn
use std::io
use std::text

void Main() {
    io::Print("age: ")
    int age = 0
    age = try ToType(io::Scan(), int) or (str why) {
        io::PrintLn(why)
        return
    }
    io::PrintLn("next year ", age + 1)

    io::Print("numbers: ")
    str[] w <- text::Split(io::Scan(), " ")
    int sum = 0
    loop range(int i = 0 until w.Len()) {
        sum = sum + (try ToType(w[i], int) or 0)
    }
    io::PrintLn("sum ", sum)
}
```

```input
20
1 2  3
```

```output
age: next year 21
numbers: sum 6
```

표 모양 출력과 찾기:

```bbn
use std::io
use std::text

void Main() {
    str[] cols <- text::Fields("  hp 7   max 20 ")
    str hp <- text::PadLeft(cols[1], 3)
    str bar <- text::Repeat("#", 7)
    str avg <- text::FormatFloat(7.0 / 20.0, 2)
    io::PrintLn("HP:", hp, "/", cols[3], " [", bar, "] ", avg)

    str s = "a,b,c"
    int at = 0
    loop (text::ContainsFrom(s, ",", at)) {
        at = text::FindFrom(s, ",", at)
        io::Print(at, " ")
        at = at + 1
    }
    io::PrintLn(text::StartsWith(s, "a,"))
}
```

```output
HP:  7/20 [#######] 0.35
1 3 true
```

입력 끝까지 읽기:

```bbn
use std::io

void Main() {
    int n = 0
    loop (!io::AtEnd()) {
        str line <- io::Scan()
        n = n + 1
    }
    io::PrintLn(n, " lines")
}
```

```input
a
b
```

```output
2 lines
```

입력 전부를 한 번에 받기 (`ReadAll`은 표준 입력이 파일이나 파이프일 때 특히 유용합니다):

```bbn
use std::io
use std::text

void Main() {
    str all <- io::ReadAll()
    str[] words <- text::Split(all, "\n")
    io::PrintLn(words.Len(), " lines, last: ", words[words.Len() - 1])
}
```

```input
a
bb
```

```output
2 lines, last: bb
```

- `{ A, B }` 목록을 쓰면 그 함수만 쓸 수 있다는 선언이 됩니다. 빈 `{}`는 오류입니다.
- 라이브러리 이름(`io`, `text`)은 변수 이름과 따로라서 `str text`처럼 써도 됩니다.
- 이름만으로 부르는 방식(`use std::io::*`)은 없습니다. 호출 자리에서 출처가 보이게 하기 위해서입니다.
- `use std::text as t`처럼 `as`로 이 파일 안에서 쓸 라이브러리 이름을 짧게 바꿀 수 있습니다(`t::Trim(s)`). 목록은 그 뒤에 씁니다: `use std::text as t { Trim }`. `::`가 붙어 있으면 다른 파일이라는 규칙은 그대로입니다.

## 15. 내 라이브러리: 파일 나누기

다른 `.bbn` 파일을 `use "경로"`로 가져오면 그 파일이 라이브러리가 됩니다. 쓰는 법은 표준 라이브러리와 같습니다.

```bbn
// file: geo.bbn
pub struct Point {
    int x
    int y

    int Sum() {
        return x + y
    }
}

pub int Dist2(Point p) {
    return Square(p.x) + Square(p.y)
}

int Square(int v) {          // pub이 없으면 geo.bbn 안에서만 쓸 수 있다
    return v * v
}
```

```bbn
use std::io
use "geo.bbn"

void Main() {
    geo::Point p = geo::Point{x: 3, y: 4}
    io::PrintLn(geo::Dist2(p), " ", p.Sum())
}
```

```output
25 7
```

```sh
bbnc run main.bbn          # geo.bbn은 bbnc가 알아서 찾아 함께 컴파일한다
```

| 규칙 | 설명 |
|---|---|
| 이름 | 라이브러리 이름은 파일 이름에서 `.bbn`을 뺀 것입니다: `use "lib/geo.bbn"` → `geo::`. 파일 이름은 영문, 숫자, `_`로 짓습니다. `use "lib/geo.bbn" as g`처럼 `as`로 이 파일 안에서 쓸 이름을 정할 수 있습니다 (`g::Point`). 이때는 파일 이름에 제한이 없습니다. |
| 경로 | `use`를 쓴 파일이 있는 폴더 기준입니다. 하위 폴더(`lib/geo.bbn`)와 `../`를 쓸 수 있습니다. 구분자는 Windows에서도 `/`이고 절대 경로는 쓸 수 없습니다. |
| 공개 | **기본은 숨김입니다.** 다른 파일에서 쓸 함수, 구조체, enum, const 앞에 `pub`을 붙이거나, `pubSOF`와 `pubEOF` 사이에 둡니다 (아래). `pub struct`의 필드와 메서드는 모두 공개됩니다. |
| 타입 | 다른 파일의 구조체는 `geo::Point`로 씁니다 (선언, 매개변수, `geo::Point{...}`, `geo::Point[]`). 메서드와 필드는 그냥 `.`으로 씁니다. |
| 목록 | `use "geo.bbn" { Point, Dist2 }`처럼 쓸 이름만 허용할 수 있습니다. |
| 이름 공간 | 파일마다 이름이 따로입니다. 두 파일에 같은 이름의 함수가 있어도 됩니다. |
| Main | `bbnc run`에 준 파일에만 둡니다. 가져온 파일에 `Main`이 있으면 오류입니다. |
| 순환 | 서로 가져오기(`a` → `b` → `a`)는 오류입니다. 함께 쓰는 부분을 세 번째 파일로 옮깁니다. |
| 한 번만 | 여러 파일이 같은 파일을 가져와도 한 번만 컴파일합니다. |

**공개 영역 `pubSOF` … `pubEOF`**: 공개할 선언이 많으면 하나하나 `pub`을 붙이는 대신 영역으로 묶습니다. 영역 안은 들여쓰기 없이 평소처럼 씁니다. 편집기에서 `pubSOF`를 검색하면 공개 부분을 바로 찾을 수 있습니다.

```bbn
// file: shapes.bbn
int Twice(int v) {          // 영역 밖: 숨김
    return v * 2
}

pubSOF
struct Pair {
    int a
    int b

    int Sum() {
        return Twice(a) + b
    }
}

Pair Make(int a, int b) {
    return Pair{a: a, b: b}
}
pubEOF
```

```bbn
use std::io
use "shapes.bbn"

void Main() {
    shapes::Pair p = shapes::Make(2, 5)
    io::PrintLn(p.Sum())
}
```

```output
9
```

- `pubSOF`와 `pubEOF`는 맨 바깥에 한 줄씩 씁니다. 구조체나 함수 안에는 쓸 수 없습니다.
- 예약어가 아니라 그 자리에서만 표시로 읽는 낱말입니다(`range`, `until`과 같음). 다른 곳에서는 이름으로 써도 됩니다.
- 영역은 겹칠 수 없고(`pubSOF` 안에 또 `pubSOF`), 파일이 끝나기 전에 `pubEOF`로 닫아야 합니다. 한 파일에 영역이 여러 개 있어도 됩니다.
- 영역 안의 `pub`은 필요 없다는 경고(W0002)가 납니다. `use`는 영역 안에 둘 수 없습니다.

- `pub` 함수가 숨긴 구조체나 enum을 주고받거나, `pub struct`가 그런 타입을 필드로 가지면 오류(R0024)입니다. 밖에서는 그 타입의 이름을 쓸 수 없기 때문입니다.
- 가져오기는 컴파일할 때만의 일입니다. 모든 파일이 실행 파일 하나로 합쳐지고, 실행 비용은 없습니다.

## 16. 실행 중 오류

컴파일러가 미리 막을 수 없는 오류는 실행 중에 검사합니다. 오류가 나면 소스 위치와 이유를 출력하고 **종료 코드 101**로 멈춥니다.

```bbn
use std::io

void Main() {
    int[] xs = [1, 2, 3]
    io::PrintLn(xs[3])
}
```

```runtime
example.bbn:5:17: runtime error: index 3 out of range for length 3
```

검사하는 것: 배열·문자열 범위, 정수 넘침, 0으로 나누기, 밀기 횟수 범위, 종료 코드 범위, 표준 라이브러리 함수의 잘못된 인자(글자 중간 자르기, 없는 텍스트 찾기, 음수의 `Sqrt` 등), 숫자 변환 범위, 끝난 입력 읽기. 문자열을 숫자로 바꾸는 `ToType`의 실패는 실행 중 오류가 아니라 `| Fail`입니다 ([5절](#문자열을-숫자로)). 목록과 고치는 법은 [ERRORS.md](ERRORS.md)에 있습니다.

## 17. 없는 것

일부러 넣지 않은 기능입니다. 비용이나 상태 변화가 코드에서 보이지 않게 되기 때문입니다.

| 없는 것 | 이유 |
|---|---|
| 가비지 컬렉터, 참조 카운트 | 멈춤과 숨은 비용 |
| copy-on-write | 복사가 언제 일어나는지 숨겨짐 |
| 타입 추론 (`auto`, `var`) | 타입이 코드에 보이게 |
| 예외 (`throw`/`catch`) | 실패가 반환 타입에 보이게 (`\| Fail`) |
| 호출 쪽 표시 없는 이동 | `F(<-a)`처럼 상태 변화를 보이게 |
| 참조를 돌려주기, 참조를 담는 변수 | 빌림은 매개변수에서만 (`mut T x` 포함). 결과는 값으로 돌려줍니다 |
| 세미콜론 | 줄바꿈이 문장 끝 |
| 바꿀 수 있는 전역 변수 | 숨은 공유 상태. 고정 값은 `const`. |

아직 없는 것(0.2에서 검토): 제네릭(정해진 제약 몇 개와 함께), 맵(사전), `Optional<T>`(제네릭과 함께), 값을 품는 enum, 배열을 도는 for-each(지금은 `loop range(int i = 0 until xs.Len())`), 구조체로의 `ToType` 변환, 경로 다루기(`std::path`), 1비트씩 담는 bool 배열.

## 18. 문법 요약

앞 절의 규칙을 한곳에 모은 것입니다. `[ ]`는 생략 가능, `{ }*`는 0번 이상 반복, `|`는 둘 중 하나입니다.

### 예약어

`struct` `enum` `const` `pub` `use` `mut` `void` `return` `if` `else` `loop` `break` `continue` `match` `try` `or` `Fail` `free` `true` `false`

그 자리에서만 낱말로 읽는 문맥 단어: `range`, `until`(반복), `pubSOF`, `pubEOF`(공개 구역), `as`(`use`의 별명). 다른 곳에서는 이름으로 쓸 수 있습니다.

내장 이름(다시 정의할 수 없음): 타입 `int` `i8` `i16` `i32` `i64` `u8` `u16` `u32` `u64` `float` `bool` `str`, 함수 `ToType` `Min` `Max` `Abs` `Clamp`.

### 파일

```text
파일      = { use }* { 항목 | 공개구역 }*
use       = "use" "std::" 이름 [ "as" 이름 ] [ "{" 이름 { "," 이름 }* "}" ]
          | "use" "\"경로.bbn\"" [ "as" 이름 ] [ "{" 이름 { "," 이름 }* "}" ]
공개구역  = "pubSOF" { 항목 }* "pubEOF"          (맨 바깥, 각자 한 줄)
항목      = [ "pub" ] ( 함수 | 구조체 | enum | 상수 )
함수      = 반환타입 이름 "(" [ 매개변수 { "," 매개변수 }* ] ")" 블록
매개변수  = [ "mut" ] 타입 이름 [ "<-" ]         (<- : 이동으로 받음, mut : 부른 쪽 값을 바꿈. 둘을 함께 쓸 수 없음)
반환타입  = "void" | 타입 | ( "void" | 타입 ) "|" "Fail"
구조체    = "struct" 이름 "{" { 타입 이름 | 메서드 }* "}"
메서드    = [ "mut" ] 함수
enum      = "enum" 이름 "{" 이름 { "," 이름 }* "}"
상수      = "const" 타입 이름 "=" 상수식
타입      = 이름 | 라이브러리 "::" 이름 | 타입 "[]"
```

### 문장

```text
블록      = "{" { 문장 줄바꿈 }* "}"
문장      = 타입 이름 ( "=" | "<-" ) 식                 변수 선언 (값은 반드시)
          | 자리 ( "=" | "<-" ) 식                      대입, 이동
          | 자리 ( "=" | "<-" ) try호출 "or" 실패블록
          | 호출 | try호출 [ "or" ( 식 | 실패블록 ) ]
          | "if" "(" 식 ")" 블록 [ "else" ( 블록 | if문 ) ]
          | "loop" "(" 식 ")" 블록
          | "loop" "range" "(" 정수타입 이름 "=" 식 "until" 식 ")" 블록
          | "match" "(" 식 ")" "{" { 갈래 }* "}"
          | "break" | "continue" | "return" [ 식 ] | "free" "(" 이름 ")"
갈래      = 갈래값 { "," 갈래값 }* 블록 | "else" 블록
갈래값    = 이름 | 이름 "::" 이름 | 상수식          (enum이면 값 이름, 정수면 숫자·문자·const)
실패블록  = 블록 | "(" "str" 이름 ")" 블록          (이름: 실패 이유, 블록 안에서만)
자리      = 이름 | 자리 "." 이름 | 자리 "[" 식 "]"
```

### 식

```text
식        = 단항 { 이항연산자 단항 }*
단항      = { "-" | "!" | "~" } 기본
기본      = 리터럴 | 이름 | 라이브러리 "::" 이름 | 호출 | 메서드호출
          | 기본 "." 이름 | 기본 "[" 식 "]" | "(" 식 ")"
          | enum이름 "." 값 | 라이브러리 "::" enum이름 "." 값
          | 구조체이름 "{" [ 이름 ":" [ "<-" ] 식 { "," … }* ] "}"
          | "[" [ [ "<-" ] 식 { "," … }* ] "]"
          | "Fail" "(" 식 ")"
호출      = 이름 "(" 인자들 ")" | 라이브러리 "::" 이름 "(" 인자들 ")"
인자      = [ "<-" | "mut" ] 식                  (<- : 이동으로 넘김, mut : 바꾸도록 넘김)
try호출   = "try" ( 호출 | 메서드호출 )
리터럴    = 정수(10진, 0x, 0b, _ 구분) | 실수(1.0) | 'c' | "문자열" | true | false
```

연산자 우선순위 (낮음 → 높음): `||` < `&&` < `==` `!=` < `<` `<=` `>` `>=` < `+` `-` `|` `^` < `*` `/` `%` `<<` `>>` `&` < 단항 `-` `!` `~`

### 한 줄 규칙

- 줄바꿈이 문장을 끝냅니다. 줄이 연산자, `(`, `[`, `,`, `<-`로 끝나면 이어집니다.
- `else`는 `}`와 같은 줄에, `match` 갈래는 한 줄에 하나씩 씁니다.
- 변환은 `ToType(값, 타입)`, 라이브러리는 `::`, 필드·메서드·enum 값은 `.`입니다. `str` → 숫자 변환만 실패할 수 있어 `try ToType(s, int)`로 씁니다.

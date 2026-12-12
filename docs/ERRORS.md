# bibian 오류와 고치는 법

오류 메시지는 무엇이 틀렸는지와 **어떻게 고치는지**를 함께 알려 줍니다. 이 문서는 메시지를 더 자세히 풀고 예제를 보여 줍니다.
예제의 출력은 테스트가 실제 컴파일러로 확인합니다.

- [1. 오류 읽는 법](#1-오류-읽는-법)
- [2. 자주 만나는 오류](#2-자주-만나는-오류)
- [3. 전체 목록](#3-전체-목록)
- [4. 실행 중 오류](#4-실행-중-오류)
- [5. C 컴파일러 오류](#5-c-컴파일러-오류)
- [6. 명령 오류](#6-명령-오류)

## 1. 오류 읽는 법

```text
hello.bbn:5:17: error[R0002]: unknown name 'cout'; did you mean 'count'?
```

| 부분 | 뜻 |
|---|---|
| `hello.bbn:5:17` | 파일, 줄, 칸 (1부터 셉니다) |
| `error` / `warning` | 오류는 실행 파일을 만들지 않습니다. 경고는 알려 주기만 합니다. |
| `[R0002]` | 오류 코드. 아래 표에서 찾을 수 있습니다. |
| `;` 뒤 | 고치는 법 |

오류 코드의 첫 글자는 컴파일러의 어느 단계에서 났는지를 뜻합니다.

| 글자 | 단계 | 흔한 원인 |
|---|---|---|
| `L` | 글자 읽기 | 쓸 수 없는 문자, 닫지 않은 문자열 |
| `P` | 문법 | 괄호, 줄바꿈, 문장 모양 |
| `R` | 이름 | 모르는 이름, `use` 빠짐, 중복 선언 |
| `T` | 타입 | 타입이 맞지 않음, `try` 빠짐, `<-` 빠짐 |
| `O` | 소유권 | 이동한 값 사용, 빌린 값 수정 |
| `W` | 경고 | 불필요한 복사 |

### 어떤 오류가 보이나 (우선순위)

오류가 여러 개일 때 무엇을 보여 줄지는 다음 규칙으로 정해져 있어서, 같은 코드는 언제나 같은 오류를 같은 순서로 냅니다.

1. **앞 단계가 먼저입니다.** `L` → `P` → `R` → `T` → `O` 순서로 검사하고, 한 단계에 오류가 있으면 다음 단계는 검사하지 않습니다. 앞 단계 오류를 고치면 뒤 단계 오류가 새로 나타날 수 있습니다.
2. **줄 순서로 보입니다.** 파일 안에서 위에서 아래로, 여러 파일이면 불러온 순서대로입니다.
3. **한 줄에는 오류 하나만 보입니다.** 그 줄에서 컴파일러가 가장 먼저 찾은 오류입니다. 안쪽 식을 먼저 검사하므로 보통 원인이 남고, 그 결과로 생긴 바깥 오류는 숨습니다. 그 오류를 고치면 같은 줄의 다음 오류가 보입니다.
4. **최대 50줄까지 보입니다.** 넘으면 마지막에 `bbnc: N more error lines not shown`이 붙습니다.
5. 경고는 숨기지 않습니다.

`bbnc`의 종료 코드: 0 성공, 1 컴파일 오류 (또는 C 컴파일러 문제), 2 명령을 잘못 씀.
만든 프로그램의 종료 코드: 0 정상, 1 `Main`이 `Fail`을 돌려줌, 101 실행 중 오류.

## 2. 자주 만나는 오류

### 둥근 따옴표, 서식 있는 문서 — L0001

```bbn
use std::io

void Main() {
    io::PrintLn(“hello”)
}
```

```text
example.bbn:4:17: error[L0001]: unexpected character U+201C; names use only ASCII letters, digits and '_'
```

`“ ”`는 워드나 macOS 텍스트 편집기가 자동으로 바꾼 따옴표입니다. 일반 텍스트 편집기(VS Code, 메모장)에서 `"`로 다시 씁니다.
첫 줄부터 L0001이 쏟아지면 파일이 서식 있는 문서(RTF)로 저장된 것입니다. 일반 텍스트로 다시 저장합니다.

### 라이브러리를 use 하지 않음 — R0002, R0016

```bbn
void Main() {
    PrintLn("hello")
}
```

```text
example.bbn:2:5: error[R0002]: unknown name 'PrintLn'; it is in 'std::io': add 'use std::io' and call 'io::PrintLn(...)'
```

```bbn
void Main() {
    io::PrintLn("hello")
}
```

```text
example.bbn:2:5: error[R0016]: library 'io' is not used; add 'use std::io' at the top
```

파일 맨 위에 `use std::io`를 쓰고 `io::PrintLn(...)`으로 부릅니다.

### 오타 — R0002

```bbn
use std::io

void Main() {
    int count = 1
    io::PrintLn(cout)
}
```

```text
example.bbn:5:17: error[R0002]: unknown name 'cout'; did you mean 'count'?
```

### 옛 표기 — P0024, R0015

```bbn
use std.io

void Main() {
}
```

```text
example.bbn:1:8: error[P0024]: library paths use '::'; write 'use std::io'
```

```bbn
use std::io

void Main() {
    io.PrintLn("hi")
}
```

```text
example.bbn:4:5: error[R0015]: 'io' is a library; write 'io::PrintLn(...)'
```

0.0.3부터 라이브러리는 `::`로 씁니다: `use std::io`, `io::PrintLn(...)`.

### 내 라이브러리의 숨긴 이름 — R0020

```bbn
// file: geo.bbn
pub int Dist2(int x, int y) {
    return Square(x) + Square(y)
}

int Square(int v) {
    return v * v
}
```

```bbn
use "geo.bbn"

void Main() {
    int a = geo::Square(3)
}
```

```text
example.bbn:4:13: error[R0020]: 'Square' is not pub in 'geo.bbn'; mark it 'pub' there (or put it between 'pubSOF' and 'pubEOF')
```

가져온 파일의 이름은 기본으로 숨겨져 있습니다. 밖에서 쓸 함수·구조체 앞에 `pub`을 붙이거나 `pubSOF` … `pubEOF` 영역에 넣습니다.

### 정수를 실수 자리에 — T0001

```bbn
void Main() {
    float f = 1
}
```

```text
example.bbn:2:15: error[T0001]: cannot use 'int' as 'float'; write '1.0'
```

```bbn
void Main() {
    int a = 1
    float f = a
}
```

```text
example.bbn:3:15: error[T0001]: cannot use 'int' as 'float'; convert with 'ToType(a, float)'
```

암묵 변환은 없습니다. 리터럴은 `1.0`, 변수는 `ToType(a, float)`로 씁니다.

### 실패할 수 있는 함수에 try 빠짐 — T0010

```bbn
use std::fs

void Main() {
    str s <- fs::ReadFile("a.txt")
}
```

```text
example.bbn:4:14: error[T0010]: 'fs::ReadFile' can fail; write 'try fs::ReadFile(...)'
```

`try fs::ReadFile(...) or { ... }`로 실패를 처리하거나, `Main`을 `void | Fail Main()`으로 바꾸고 `try`로 위로 넘깁니다.

문자열을 숫자로 바꾸는 `ToType`도 실패할 수 있는 호출입니다 (글자가 숫자가 아닐 수 있습니다).

```bbn
use std::io

void Main() {
    int n = ToType(io::Scan(), int)
}
```

```text
example.bbn:4:13: error[T0010]: 'ToType' from 'str' to 'int' can fail when the text is not a number; write 'try ToType(...) or <value>', or 'try ToType(...) or (str why) { return }'
```

선언에서는 `int n = try ToType(s, int) or 0`처럼 기본값을 주거나, `int n = try ToType(s, int) or (str why) { return }`처럼 반드시 빠져나가는 블록을 씁니다.

### 새 값을 받을 때 <- 빠짐 — T0023, T0029

```bbn
void Main() {
    str s = ToType(1, str)
}
```

```text
example.bbn:2:13: error[T0023]: 'ToType' returns an owned 'str'; receive it with '<-'
```

```bbn
use std::io

void Main() {
    io::Scan()
}
```

```text
example.bbn:4:5: error[T0029]: the result of 'io::Scan' owns memory and would be thrown away; receive it with 'str x <- ...'
```

새로 메모리를 만들어 돌려주는 함수의 결과는 `<-`로 받습니다. 결과를 버리는 것도 오류입니다.

### 이동한 값을 다시 씀 — O0001

```bbn
use std::io

void Main() {
    str a = "hi"
    str b <- a
    io::PrintLn(a)
}
```

```text
example.bbn:6:17: error[O0001]: 'a' was moved at 5:14 and cannot be used; assign a new value first
```

`<-` 뒤에 `a`는 비어 있습니다. `b`를 쓰거나, 둘 다 필요하면 `str b = a`로 복사합니다.

### 이동하는 인자에 <- 빠짐 — O0002

```bbn
void Keep(str s <-) {
}

void Main() {
    str a = "hi"
    Keep(a)
}
```

```text
example.bbn:6:10: error[O0002]: parameter 's' takes ownership; write 'Keep(<-a)'
```

함수가 값을 가져가면 호출 자리에도 `<-`를 씁니다. 반대로 빌리기만 하는 매개변수에 `<-`를 쓰면 O0003입니다.

### 빌린 값을 바꿈 — O0010

```bbn
void Add(int[] xs) {
    xs.Push(1)
}

void Main() {
    int[] a = []
    Add(a)
}
```

```text
example.bbn:2:5: error[O0010]: 'xs' is borrowed and cannot be modified; declare it 'mut int[] xs' to change the caller's value, or take ownership with 'int[] xs <-'
```

표시 없는 매개변수는 읽기 전용입니다. 부른 쪽의 값을 그 자리에서 바꾸려면 `mut` 매개변수로 받고, 호출에도 `mut`을 씁니다.

```bbn
void Add(mut int[] xs) {
    xs.Push(1)
}

void Main() {
    int[] a = []
    Add(mut a)
}
```

### 숨은 복사 — O0007, O0011

```bbn
struct P {
    str name
}

void Main() {
    str n = "Kim"
    P p = P{name: n}
}
```

```text
example.bbn:7:13: error[O0007]: 'n' would be copied without '='; write '<-n' to move it, or copy it into a variable first
```

```bbn
str First(str[] xs) {
    return xs[0]
}

void Main() {
}
```

```text
example.bbn:2:12: error[O0011]: returning 'xs[0]' would copy it without '='; copy it first, e.g. 'str c = xs[0]', and return 'c'
```

bibian에서 복사는 언제나 `=`로 보여야 합니다. 옮길지(`<-`) 복사할지(`=`)를 직접 적습니다.

### 모든 경로에서 return 하지 않음 — T0018

```bbn
int Sign(int n) {
    if (n > 0) {
        return 1
    }
}

void Main() {
}
```

```text
example.bbn:1:5: error[T0018]: 'Sign' must return a 'int' on every path; add a 'return' at the end
```

### match가 빠뜨린 값 — T0033

`enum`에 값을 더하면, 그 값을 다루지 않는 `match`가 모두 오류로 나옵니다. 고칠 곳을 컴파일러가 찾아 주는 것입니다.

```bbn
enum Light { Red, Yellow, Green }

int Wait(Light l) {
    match (l) {
        Red { return 30 }
        Green { return 0 }
    }
}

void Main() {
}
```

```text
example.bbn:4:5: error[T0033]: 'match' does not handle 'Yellow'; add it or an 'else'
```

고치기: `Yellow { return 5 }`를 더합니다. 나머지를 한꺼번에 다루려면 `else { return 5 }`를 씁니다. 다만 `else`가 있으면 나중에 값을 더해도 컴파일러가 알려 주지 않습니다.

### else 위치 — P0014

```bbn
void Main() {
    if (true) {
    }
    else {
    }
}
```

```text
example.bbn:4:5: error[P0014]: 'else' must be on the same line as '}'
```

줄바꿈이 문장을 끝내므로 `} else {`로 씁니다.

### 불필요한 깊은 복사 — W0001 (경고)

```bbn
use std::io

void Main() {
    str a = "hello"
    str b = a
    io::PrintLn(b)
}
```

```text
example.bbn:5:13: warning[W0001]: 'b' is a deep copy that is never modified; use 'a' directly or pass it as an argument
```

경고라서 실행은 됩니다. `b` 없이 `a`를 직접 쓰면 복사 비용이 사라집니다.

## 3. 전체 목록

메시지의 `'x'`, `'T'` 자리에는 실제 이름과 타입이 들어갑니다.

### L: 글자 읽기

| 코드 | 뜻 | 고치는 법 |
|---|---|---|
| L0001 | 쓸 수 없는 문자 | 지웁니다. 이름은 영문, 숫자, `_`만. 둥근 따옴표는 `"`로. |
| L0002 | 문자열을 닫지 않음 | 같은 줄에서 `"`로 닫습니다. |
| L0003 | 잘못된 숫자 | `_`는 숫자 사이에만 씁니다. `0x` 뒤에는 `0`-`9`, `a`-`f`, `0b` 뒤에는 `0`, `1`만 씁니다. 지수 표기(`1e3`)는 없습니다. |
| L0004 | 문자 리터럴이 한 바이트가 아님 | `'가'`처럼 여러 바이트면 문자열 `"가"`를 씁니다. |
| L0005 | 빈 문자 리터럴 `''` | 따옴표 사이에 문자 하나를 씁니다. |
| L0006 | 모르는 이스케이프 | `\n`, `\t`, `\r`, `\\`, `\'`, `\"`, `\0`만 씁니다. |
| L0007 | 문자 리터럴을 닫지 않음 | `'`로 닫습니다. |

### P: 문법

| 코드 | 뜻 | 고치는 법 |
|---|---|---|
| P0001 | 매개변수 뒤 `)` 없음 | `)`를 씁니다. |
| P0002 | 필드 타입 없음 | `타입 이름`으로 씁니다 (`int x`). |
| P0003 | `if`, `loop`, `free`, `Fail` 뒤 `(` 없음 | 괄호로 감쌉니다: `if (x > 0)`. |
| P0004 | `)` 없음 | 여는 괄호와 짝을 맞춥니다. |
| P0005 | 이름이 와야 함 | 구조체, 함수, 매개변수, 필드 이름을 씁니다. |
| P0006 | `{` 또는 `}` 없음 | 중괄호 짝을 맞춥니다. 본문은 언제나 중괄호가 필요합니다. |
| P0007 | 타입이 와야 함 | `void`는 반환 타입에만, `\|` 뒤에는 `Fail`만 씁니다. |
| P0008 | 식이 와야 함 | 값이나 식을 씁니다. |
| P0009 | 문장이 끝나야 함 | 한 줄에 문장 하나. 선언에는 `=` 또는 `<-`와 값이 필요합니다. |
| P0010 | 호출과 대입만 문장이 될 수 있음 | `a == b`를 썼다면 `a = b`. 값만 있는 줄은 지웁니다. |
| P0011 | `try` 뒤에 호출이 없음 | `try F(...)`로 씁니다. |
| P0012 | 이름과 메서드만 부를 수 있음 | 호출하려는 것이 함수인지 확인합니다. |
| P0013 | 맨 바깥에는 함수와 구조체만 | 변수와 문장은 함수 안에 씁니다. |
| P0014 | `else`가 `}`와 다른 줄 | `} else {`로 씁니다. |
| P0015 | 필드 이름 뒤 `:` 없음 | `P{x: 1}`로 씁니다. |
| P0016 | `]` 없음 | 대괄호 짝을 맞춥니다. |
| P0017 | `loop` 모양이 틀림 | `loop (조건) { }` 또는 `loop range(int i = 0 until n) { }`. |
| P0018 | `mut`은 메서드에만 | 함수나 매개변수에서 `mut`을 뺍니다. |
| P0019 | `loop range` 안 모양이 틀림 | `loop range(int i = 0 until n)`: `=` 시작 값, `until` 끝 값. |
| P0020 | `use`가 다른 선언 뒤에 있음 | `use`를 파일 맨 위로 옮깁니다. |
| P0021 | 빈 `use` 목록 `{}` | `{}`를 지우면 라이브러리 전체를 씁니다. |
| P0022 | `or e { }`처럼 타입 없이 이름만 붙임 | 이유가 필요 없으면 `or { ... }`, 필요하면 `or (str e) { ... }`로 씁니다. |
| P0023 | 중첩이 너무 깊음 (1000단계 초과) | 식이나 블록을 나눕니다. |
| P0024 | `::`를 잘못 씀, 옛 표기 `use std.io` | `use std::io`, `io::F(...)`, `geo::Point{...}`. `::` 앞에는 라이브러리 이름만 옵니다. |
| P0025 | `pub`을 잘못된 곳에 씀, 공개 영역 안의 `use` | `pub`은 맨 바깥의 함수와 구조체에만 붙입니다. 필드·메서드는 `pub struct`면 모두 공개입니다. `use`는 파일 맨 위로. |
| P0026 | `pubSOF`/`pubEOF`의 짝이나 위치가 틀림 | 영역은 겹칠 수 없습니다. `pubEOF` 앞에는 `pubSOF`가 있어야 하고, 둘 다 맨 바깥에 한 줄씩 씁니다. |
| P0027 | `pubSOF`를 닫지 않음 | 마지막 공개 선언 뒤에 `pubEOF`를 씁니다. |
| P0028 | `enum` 모양이 틀림 (값이 없음, 쉼표 빠짐) | `enum Color { Red, Green }`처럼 값을 쉼표로 나눠 씁니다. |
| P0031 | `or (이유) { }` 모양이 틀림 | 타입은 `str`만 되고, 뒤에 블록이 와야 합니다: `or (str why) { ... }`. |
| P0030 | `const` 모양이나 위치가 틀림 | `const int MAX = 100`처럼 값을 주고, 함수 밖 맨 바깥에 씁니다. |
| P0029 | `match` 모양이 틀림 | 갈래마다 한 줄에 `Red { }`, 여러 값은 `Red, Green { }`, `else { }`는 맨 끝에 하나. |

### R: 이름

| 코드 | 뜻 | 고치는 법 |
|---|---|---|
| R0001 | 이미 있는 이름 | 다른 이름을 씁니다. 안쪽 블록에서 바깥 이름을 가리는 것도 안 됩니다. 구조체의 필드·메서드는 메서드 안에서 `self.` 없이 쓰이므로 같은 파일의 함수·상수·타입과 이름이 같을 수 없습니다. 같은 `use`를 두 번 쓰지 않습니다. |
| R0002 | 모르는 이름 | 오타를 고칩니다(비슷한 이름을 알려 줍니다). 라이브러리 함수면 `use`를 더하고 `io::PrintLn(...)`처럼 라이브러리 이름을 붙여 부릅니다. 0.0.4 전의 `ToInt(x)`, `ToStr(x)`는 `ToType(x, int)`, `ToType(x, str)`로 씁니다. |
| R0003 | `Main`이 없음 | `void Main() { }`을 더합니다. |
| R0004 | 모르는 타입 | 타입 이름을 고칩니다. `ToType`의 두 번째 인자에는 `int`처럼 타입 이름을 씁니다. |
| R0005 | 함수가 아닌 것을 부름 | 구조체는 `S{...}`로 만듭니다. enum은 `Color.Red`처럼 값을 씁니다. 타입 변환은 `ToType(x, int)`처럼 함수로 합니다. |
| R0006 | 구조체가 아닌 것으로 `{...}` | 구조체 이름을 씁니다. |
| R0008 | 반복 밖의 `break`/`continue` | `loop` 안에서만 씁니다. |
| R0009 | 값이 아닌 것을 값으로 씀 | 함수는 `F(...)`로 부르고, 라이브러리는 `io::F(...)`로 씁니다. enum은 `Color.Red`처럼 값 하나를 씁니다. |
| R0011 | 모르는 라이브러리 | 메시지가 보여 주는 목록(`std::fs`, `std::io`, `std::text`)에서 고릅니다. |
| R0012 | 라이브러리에 없는 함수·구조체·상수 | 이름을 확인합니다 ([GRAMMAR.md 14절](GRAMMAR.md#14-표준-라이브러리)). |
| R0013 | `use ... { }` 목록에 없는 함수 | 목록에 더하거나 목록을 지웁니다. |
| R0015 | 옛 표기 `io.F(...)` | `io::F(...)`로 씁니다. |
| R0016 | `use` 하지 않은 라이브러리를 씀 (또는 `as`로 바꾼 이름 대신 원래 이름을 씀) | 맨 위에 `use std::이름` 또는 내 파일이면 `use "이름.bbn"`을 더합니다. `as t`로 바꿨으면 `t::`로 씁니다. |
| R0017 | 가져올 파일을 읽을 수 없음 | 파일 이름을 확인합니다. 경로는 `use`를 쓴 파일이 있는 폴더 기준입니다. |
| R0018 | 라이브러리 이름이 될 수 없는 파일 이름 (`my-lib.bbn`) | 파일 이름을 영문, 숫자, `_`로 바꾸거나 (`my_lib.bbn`), `use "my-lib.bbn" as lib`처럼 이름을 붙입니다. |
| R0019 | 경로 형식이 틀림 (절대 경로, `\`, `.bbn`이 아님) | `lib/geo.bbn`처럼 `/`로 쓴 상대 경로를 씁니다. |
| R0020 | 가져온 파일의 `pub`이 아닌 이름을 씀 | 그 파일에서 선언 앞에 `pub`을 붙이거나 `pubSOF` … `pubEOF` 사이로 옮깁니다. |
| R0021 | 파일끼리 서로 가져옴 | 함께 쓰는 부분을 세 번째 파일로 옮깁니다. |
| R0022 | 가져온 파일에 `Main`이 있음 | `Main`을 지우거나, 그 파일을 직접 실행합니다. |
| R0023 | 한 파일에서 같은 라이브러리 이름을 두 번 씀 (`a/geo.bbn`과 `b/geo.bbn`, 또는 `std::io`와 `io.bbn`) | 하나에 `as`로 다른 이름을 붙입니다 (`use "b/geo.bbn" as geo2`). |
| R0024 | `pub` 함수·구조체가 숨긴 구조체나 enum을 드러냄 | 그 구조체나 enum에도 `pub`을 붙입니다. |
| R0025 | enum에 없는 값 (`Color.Purple`) | 값 이름을 고칩니다(비슷한 이름을 알려 줍니다). |

### T: 타입

| 코드 | 뜻 | 고치는 법 |
|---|---|---|
| T0001 | 타입이 맞지 않음 | 변환 함수를 씁니다(`ToType(a, float)`). 실수 자리의 정수 리터럴은 `1.0`. |
| T0002 | 정수 리터럴이 타입 범위를 넘음 | 메시지가 보여 주는 범위 안의 값을 쓰거나 더 큰 타입을 씁니다. |
| T0003 | 그 타입에 쓸 수 없는 연산자 | 예: `str`에는 `+`가 없습니다. 비트 연산(`&` `\|` `^` `~` `<<` `>>`)은 정수에만 씁니다. |
| T0004 | 인자 개수가 다름 | 선언을 보고 개수를 맞춥니다. |
| T0005 | 변환·출력할 수 없는 타입 | 숫자 타입으로는 숫자와 `str`(`try`와 함께), `ToType(x, str)`은 숫자와 `bool`(`str`에서 `str`은 안 됨), enum은 `int`로만. 구조체는 필드를 따로 출력합니다. `Min`, `Max`는 숫자만, `Abs`는 부호 있는 정수와 `float`만 받습니다. |
| T0006 | 그런 메서드가 없음 | 필드면 `()` 없이 씁니다. 배열에 더하기는 `Push`, 문자열에 붙이기는 `Append`입니다. `Sort`는 숫자와 `str` 배열에만 있습니다. 원소 빼기는 `RemoveAt(i)`, 끝 원소 꺼내기는 `Pop()`입니다. `Contains`, `IndexOf`는 숫자, `bool`, `str`, enum 배열에만 있습니다. 문자열 길이는 `ByteLen()`입니다. |
| T0007 | 그런 필드가 없음 | 메서드면 `()`를 붙여 부릅니다. |
| T0008 | 인덱스로 쓸 수 없는 타입 | `str`은 `s.ByteAt(i)`를 씁니다. |
| T0009 | `[]`의 원소 타입을 알 수 없음 | 타입이 적힌 변수에 담습니다: `int[] e = []`. |
| T0010 | 실패할 수 있는 함수에 `try` 없음 (`str` → 숫자 `ToType` 포함) | `try F(...)`, `try F(...) or 값`, `try F(...) or { }`. |
| T0011 | 실패하지 않는 함수에 `try` | `try`를 지웁니다. `ToType`은 `str` → 숫자만 실패할 수 있습니다. |
| T0012 | 구조체 리터럴에 필드가 빠짐 | 모든 필드를 줍니다. |
| T0013 | 같은 필드를 두 번 줌 | 하나를 지웁니다. |
| T0014 | `or` 없는 `try`는 `\| Fail` 함수 안에서만 | 함수를 `T \| Fail`로 바꾸거나 `or`를 붙입니다. |
| T0015 | `or { }`나 `or (str why) { }`를 식 중간에 씀 | 문장, 대입, 선언의 값 전체로만 씁니다. 식 중간에는 `or 값`을 씁니다. |
| T0016 | 식 하나에 `try` 둘 이상 | 변수로 나눠 한 줄에 하나씩. |
| T0017 | `\| Fail`이 아닌 함수에서 `Fail` 반환 | 반환 타입에 `\| Fail`을 붙입니다. |
| T0018 | 어떤 경로에서 `return`이 없음 | 함수 끝에 `return`을 더합니다. |
| T0019 | 반환 값이 틀림 | 반환 타입에 맞는 값을 돌려주거나, `void` 함수에서는 값을 뺍니다. |
| T0020 | `Drop`이 있는 값을 `=`로 복사 | `<-`로 옮깁니다. |
| T0021 | `Main` 모양이 틀림 | `void Main()`, `int Main()`(종료 코드), 또는 `\| Fail`을 붙인 형태. 매개변수는 없습니다. |
| T0022 | 대입할 수 없는 곳 (상수 포함) / `free`에 변수가 아님 / 상수나 호출 결과에 값을 바꾸는 내장 메서드(`Append`, `AppendByte`, `Push`, `Sort`, `Pop`, `RemoveAt`, `Insert`, `Clear`, `Resize`, `Reverse`) | 변수, 필드, 원소에만 대입합니다. 상수는 바꿀 수 없으니 변수에 담아 씁니다. |
| T0023 | 새 소유 값을 `=`로 받음 | `<-`로 받습니다: `str s <- ToType(1, str)`. |
| T0024 | 메모리를 소유하지 않는 값에 `<-` / `free` | `=`를 씁니다. `free`는 필요 없습니다. |
| T0025 | 새 값에 `<-` | `<-`는 변수나 호출 결과에서 옮길 때만. 리터럴은 `=`. |
| T0026 | `Drop` 모양이 틀림 | `mut void Drop()`으로 씁니다. |
| T0027 | 반복 변수에 대입 | 반복 변수는 읽기 전용입니다. 다른 변수를 씁니다. |
| T0028 | 구조체가 자기 자신을 담음 | 배열로 담습니다: `S[] children`. |
| T0029 | 소유 값을 돌려주는 호출의 결과를 버림 | `<-`로 받습니다. |
| T0030 | `match`에 enum도 정수도 아닌 값을 줌 | `match`는 enum과 정수 값만 받습니다. `str`, `float`, `bool`은 `if`로 나눕니다. |
| T0031 | `match` 갈래의 값이 그 enum에 없음, 또는 enum `match`에 숫자를 씀 | 값 이름을 고칩니다. |
| T0032 | 같은 값을 두 갈래에서 다룸 | 하나를 지웁니다. |
| T0033 | `match`가 다루지 않는 값이 있음 | 빠진 값의 갈래를 더하거나 `else { }`를 더합니다. |
| T0034 | 상수가 될 수 없는 타입이나 값 (함수 호출, 배열) | 리터럴, 다른 상수, enum 값, 연산자로만 계산합니다. 타입은 숫자, `bool`, `str`, enum. |
| T0035 | 상수가 서로를 참조함 (또는 1000개를 넘는 사슬) | 순환을 끊습니다. 긴 사슬은 앞에서부터 차례로 선언합니다. |
| T0036 | 상수 계산이 넘치거나 0으로 나눔, 밀기 횟수가 범위 밖 | 값을 고치거나 더 큰 타입을 씁니다. |
| T0037 | 선언의 `or { }` 블록이 끝까지 흘러갈 수 있음 | 블록 끝에 `return`, `break`, `continue`, `os::Exit` 중 하나를 둡니다. 계속하려면 먼저 선언한 뒤 대입합니다. |
| T0038 | 정수 `match`에 `else`가 없음 | 맨 끝에 `else { }`를 더합니다. |
| T0039 | 정수 `match`의 갈래 값이 숫자·문자·const가 아님 (변수 등) | 리터럴이나 `const`를 쓰거나, `if`로 나눕니다. |

### O: 소유권

| 코드 | 뜻 | 고치는 법 |
|---|---|---|
| O0001 | 이동·해제한 값을 씀 | 새 값을 대입한 뒤 쓰거나, 이동 대신 `=`로 복사합니다. 한 분기에서만 옮겼거나 반복의 이전 회차에서 옮긴 경우도 해당합니다. |
| O0002 | 가져가는 매개변수에 `<-` 없음 | `F(<-a)`로 씁니다. |
| O0003 | 빌리는 매개변수에 `<-` | `<-`를 지웁니다. |
| O0004 | 필드·원소 하나만 이동 | 값 전체를 옮기거나 `=`로 복사합니다. |
| O0005 | 메모리를 소유하지 않는 매개변수에 `<-` | 매개변수 선언에서 `<-`를 지웁니다. |
| O0006 | 옮길 수 없는 것에 `<-` | 먼저 변수에 담은 뒤 옮깁니다. 리터럴에는 `<-`를 쓰지 않습니다. |
| O0007 | `=` 없이 복사가 일어나는 자리 | 옮기려면 `<-n`, 복사하려면 먼저 `T c = n`. |
| O0008 | 소유하지 않는 값에 `<-` (리터럴 칸, `Push`) | `<-`를 지웁니다. |
| O0010 | 빌린 매개변수를 바꿈 | `mut T x`로 받고 `F(mut a)`로 부릅니다. 또는 `T x <-`로 받아 바꾼 뒤 돌려줍니다. |
| O0011 | 빌린 값, 필드, 원소를 그대로 반환 | `T c = x.f` 뒤 `return c`. |
| O0012 | 빌린 값(`mut` 매개변수 포함)을 옮기거나 해제 | 이동 매개변수(`T x <-`)로 받습니다. |
| O0013 | `mut` 아닌 메서드에서 필드를 바꿈 | 메서드를 `mut`으로 선언합니다. |
| O0020 | 이동 인자를 바꾼 뒤 실패할 수 있음 | `Fail`을 돌려줄 수 있는 검사를 값을 바꾸기 전에 합니다. |
| O0021 | `mut` 매개변수를 옮김 (`T y <- x`) | 부른 쪽이 주인입니다. `T y = x`로 복사합니다. |
| O0022 | `mut` 매개변수에 `mut` 없이 넘김 | 호출에 `F(mut a)`처럼 씁니다. |
| O0023 | `mut`이 아닌 매개변수에 `mut`을 붙임 | `mut`을 지웁니다. |
| O0024 | `mut`으로 넘길 수 없는 값 (리터럴, 호출 결과, const, 식) | 변수, 필드, 원소를 넘깁니다. |
| O0025 | `mut`으로 넘긴 값에 다른 인자(또는 받는 값)로도 닿음 (`F(mut a, a)`, `F(mut xs[0], xs[1])`) | 한 번만 넘기거나 다른 쪽을 먼저 복사합니다. 메서드 안에서 형제 메서드에 필드를 `mut`으로 넘길 수 없습니다. |

### W: 경고

| 코드 | 뜻 | 고치는 법 |
|---|---|---|
| W0001 | 한 번도 바꾸지 않는 깊은 복사 | 원래 값을 직접 쓰거나 함수 인자로 빌려줍니다. |
| W0002 | `pubSOF` … `pubEOF` 안의 `pub` | 영역 안은 이미 공개라 `pub`을 지웁니다. |
| W0003 | 모든 값을 이미 다룬 `match`의 `else` | 절대 실행되지 않으니 `else`를 지웁니다. |

## 4. 실행 중 오류

컴파일은 됐지만 실행 중에 문제가 생기면, 프로그램은 위치와 이유를 출력하고 **종료 코드 101**로 멈춥니다.

| 메시지 | 원인 | 고치는 법 |
|---|---|---|
| `index N out of range for length L` | 배열·문자열 범위 밖 (`RemoveAt` 포함) | `i < xs.Len()`을 먼저 확인합니다. |
| `'Pop' on an empty array` | 빈 배열에 `Pop` | `xs.Len() > 0`을 먼저 확인합니다. |
| `index I out of range for 'Insert' into length N` | `Insert` 위치가 0..`Len()` 밖 | 끝에 넣을 때는 `xs.Len()`을 위치로 씁니다. |
| `'Resize' to a negative length N` | 음수 길이로 `Resize` | 길이를 확인합니다. |
| `'IndexOf' did not find the value; check with 'Contains' first` | 없는 값의 `IndexOf` | `xs.Contains(v)`로 먼저 확인합니다. |
| `'Clamp' minimum is greater than its maximum` | `Clamp(x, lo, hi)`에서 `lo > hi` | 두 경계를 바꿔 씁니다. |
| `integer overflow in '+'` | 정수 넘침 | 더 큰 타입(`i64`)을 쓰거나 값의 범위를 확인합니다. |
| `integer overflow in 'Abs'` | 가장 작은 음수의 `Abs` (`i8`의 -128 등) | 더 큰 타입으로 바꾼 뒤 `Abs`를 씁니다. |
| `exit code N out of range (0 to 255)` | `int Main()`이 0~255 밖의 값을 돌려주거나 `os::Exit`에 그런 값을 줌 | 종료 코드는 0~255로 정합니다. |
| `division by zero` | 0으로 나누기, `%` | 나누기 전에 0인지 확인합니다. |
| `shift count out of range for '<<' (must be 0 to N)` | 미는 횟수가 음수이거나 타입 비트 수 이상 | 횟수를 0~N 안으로 맞춥니다. |
| `value N out of range for 'T'` | `ToType(300, u8)`처럼 변환 범위 밖 | 범위를 확인한 뒤 변환합니다. |
| `no more input` | 입력이 끝났는데 `io::Scan()` | `loop (!io::AtEnd()) { ... }`처럼 먼저 확인합니다. |
| `Split separator is empty` | `text::Split(s, "")` | 빈 구분자는 쓸 수 없습니다. |
| `Find did not find the text; ...` | `text::Find`가 못 찾음 | 먼저 `text::Contains`로 확인합니다. |
| `FindFrom did not find the text after N; ...` | `text::FindFrom`이 못 찾음 | 같은 인자로 `text::ContainsFrom`을 먼저 확인합니다. |
| `FindFrom position N out of range for length L` / `ContainsFrom position N out of range for length L` | 시작 위치가 0..바이트 길이 밖 | 위치를 확인합니다. |
| `FindLast did not find the text; ...` | `text::FindLast`가 못 찾음 | 먼저 `text::Contains`로 확인합니다. |
| `Count text to find is empty` | `text::Count(s, "")` | 빈 텍스트는 셀 수 없습니다. |
| `Repeat count N is negative` | 음수 횟수의 `text::Repeat` | 횟수를 확인합니다. |
| `PadLeft width N is negative` (`PadRight`도) | 음수 폭 | 폭을 확인합니다. |
| `FormatFloat digits N out of range (0 to 17)` | 자릿수가 0..17 밖 | `float`의 유효 자릿수는 17자리까지입니다. |
| `Slice A to B out of range for length L` | 범위 밖 `text::Slice` | `0 <= from <= to <= s.ByteLen()`을 지킵니다. |
| `Slice A to B cuts a character in the middle` | UTF-8 글자 중간을 자름 | 글자 경계(예: `Find`가 돌려준 위치)에서 자릅니다. |
| `Replace text to find is empty` | `text::Replace(s, "", x)` | 바꿀 텍스트를 비워 둘 수 없습니다. |
| `Sqrt of a negative number` | 음수의 `math::Sqrt` | 0 이상인지 먼저 확인합니다. |
| `Pow(x, y) is not a real number` | 음수의 분수 제곱 | 밑과 지수를 확인합니다. |
| `out of memory` | 메모리 부족 | 데이터 크기를 줄입니다. |

```bbn
void Main() {
    int a = 9223372036854775807
    int b = a + 1
}
```

```runtime
example.bbn:3:13: runtime error: integer overflow in '+'
```

```bbn
use std::io

void Main() {
    str s <- io::Scan()
}
```

```input
```

```runtime
example.bbn:4:14: runtime error: no more input; check 'io::AtEnd()' first
```

**`Main`이 실패를 돌려줄 때**: `void | Fail Main()`이 `Fail`로 끝나면 `error: <이유>`를 출력하고 종료 코드 1로 끝납니다.

```console
$ bbnc run read.bbn
error: no such file 'no-such-file.txt'
```

## 5. C 컴파일러 오류

`bbnc`는 C 컴파일러로 실행 파일을 만듭니다. 그 단계의 오류는 대부분 설치 문제이며 코드 없이 `error:`로 시작합니다. 먼저 `bbnc doctor`를 실행해 보세요.

| 메시지 | 원인 | 고치는 법 |
|---|---|---|
| `C compiler 'cc' was not found` | C 컴파일러가 없음 | `bbnc doctor --fix`, 또는 `BBN_CC`에 컴파일러를 지정 |
| `cannot find the C standard library headers` | 헤더 패키지가 없음 (예: `libc6-dev`) | `bbnc doctor --fix` |
| `is not installed completely` | 컴파일러 일부(어셈블러, 링커)가 없음 | `bbnc doctor --fix` 또는 컴파일러 재설치 |
| `the Xcode command line tools are not installed` | macOS에 Command Line Tools가 없음 | `xcode-select --install` |
| `cannot write the compiled program` | 출력 폴더가 없거나 권한이 없음, 또는 그 프로그램이 아직 실행 중 | `-o` 경로와 권한을 확인하고 실행 중인 프로그램을 닫습니다. |
| `the disk is full` | 디스크 공간 부족 | 공간을 비웁니다. |
| `stopped abnormally` | 컴파일러가 죽음 (메모리 부족 등) | 다른 프로그램을 닫고 다시 시도. 반복되면 컴파일러를 업데이트합니다. |
| `does not accept an option bbnc gave it` | 너무 오래된 컴파일러, 또는 `BBN_CFLAGS`의 잘못된 옵션 | C11을 지원하는 컴파일러(gcc 4.9+, clang 3.5+)를 쓰거나 `BBN_CFLAGS`를 확인 |
| `was blocked from running` | 보안 기능(Smart App Control, 백신)이 막음 | 백신 예외를 두거나 Smart App Control을 끕니다. |
| `could not be started` | 임시 폴더에서 실행이 막힘 (Linux `noexec`) | `TMPDIR`을 바꾸거나 `bbnc build` 뒤 직접 실행 |
| `failed, and bbnc cannot tell why` | 원인을 알 수 없음 | 위에 나온 컴파일러 출력을 읽고 `bbnc doctor`로 확인 |
| `rejected the C that bbnc generated; this is a bbnc bug` | bbnc의 버그 | `bbnc doctor` 출력과 함께 [이슈](https://github.com/LN04-kor/bibian/issues)로 알려 주세요. |

`BBN_CC`나 `BBN_CFLAGS`를 직접 설정했다면 메시지 끝에 그 사실을 알려 줍니다. 설정이 원인일 수 있으니 먼저 지워 보세요.

## 6. 명령 오류

명령을 잘못 쓰면 `error:` 한 줄을 출력하고 종료 코드 2로 끝납니다.

| 메시지 | 고치는 법 |
|---|---|
| `a command comes first: 'bbnc run x.bbn' or 'bbnc check x.bbn'` | 파일 앞에 명령을 씁니다. |
| `no input file` | 파일 이름을 줍니다: `bbnc run hello.bbn`. |
| `cannot read 'x'; did you mean 'x.bbn'?` | 파일 이름과 현재 폴더를 확인합니다. |
| `unknown command 'x'` | `bbnc help`로 명령 목록을 봅니다. |
| `unknown option 'x'` | `bbnc help <명령>`으로 옵션을 봅니다. |
| `only one input file is supported` | 파일은 하나만 줍니다. |

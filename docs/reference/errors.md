# 오류 메시지 목록

bbnc가 내는 모든 오류 코드의 뜻, 예제, 실제 출력, 고치는 법입니다. 예제의 출력은 지금 컴파일러로 실행해서 얻은 그대로입니다.

## 읽는 법

```
파일:줄:칸: error[코드]: 메시지
```

- 코드의 첫 글자는 오류가 난 단계입니다. 앞 단계에서 오류가 나면 뒤 단계는 검사하지 않으므로, 위에서부터 고치면 됩니다.
- 메시지는 영어이고, 가능한 경우 `;` 뒤나 `note:` 줄에 고치는 법이 붙습니다.
- 명령줄 오류는 코드 없이 `error: ...` 한 줄입니다.

| 종료 코드 | 뜻 |
|---|---|
| 0 | 성공 |
| 1 | 소스에 오류가 있음 |
| 2 | 명령줄 오류 (잘못된 옵션, 파일 없음 등) |
| 3 | 메모리 부족 |

| 접두사 | 단계 |
|---|---|
| L | 글자 읽기 (lex) |
| P | 문법 (parse) |
| R | 이름 찾기 (resolve) |
| T | 타입 (types) |
| O | 소유권·이동 (own) |
| W | 경고 (warning) |

## 한눈에 보기

| 코드 | 내용 |
|---|---|
| [L0001](#l0001) | 허용하지 않는 글자 |
| [L0002](#l0002) | 닫히지 않은 문자열 |
| [L0003](#l0003) | 잘못된 숫자 |
| [L0004](#l0004) | 문자 리터럴이 한 바이트가 아님 |
| [L0005](#l0005) | 빈 문자 리터럴 |
| [L0006](#l0006) | 알 수 없는 이스케이프 |
| [L0007](#l0007) | 닫히지 않은 문자 리터럴 |
| [P0001](#p0001) | 매개변수 목록이 닫히지 않음 |
| [P0002](#p0002) | 필드 타입이 없음 |
| [P0003](#p0003) | `(`가 없음 |
| [P0004](#p0004) | `)`가 없음 |
| [P0005](#p0005) | 이름이 필요함 |
| [P0006](#p0006) | `{` 또는 `}`가 없음 |
| [P0007](#p0007) | 타입이 필요함 |
| [P0008](#p0008) | 식이 필요함 |
| [P0009](#p0009) | 문장·선언이 끝나지 않음 |
| [P0010](#p0010) | 문장이 될 수 없는 식 |
| [P0011](#p0011) | `try` 뒤에 호출이 없음 |
| [P0012](#p0012) | 부를 수 없는 것을 호출 |
| [P0013](#p0013) | 최상위에 올 수 없는 것 |
| [P0014](#p0014) | `else` 위치 |
| [P0015](#p0015) | 필드 이름 뒤 `:`가 없음 |
| [P0016](#p0016) | `]`가 없음 |
| [P0017](#p0017) | 잘못된 `loop` |
| [P0018](#p0018) | 필드에 `mut` |
| [P0019](#p0019) | 잘못된 범위 반복 |
| [P0020](#p0020) | `use` 위치 |
| [P0021](#p0021) | 빈 `use` 목록 |
| [P0022](#p0022) | `or` 블록에 이름 |
| [P0023](#p0023) | 중첩이 너무 깊음 |
| [R0001](#r0001) | 이미 있는 이름 |
| [R0002](#r0002) | 모르는 이름 |
| [R0003](#r0003) | `Main` 함수가 없음 |
| [R0004](#r0004) | 모르는 타입 |
| [R0005](#r0005) | 함수가 아닌 것을 호출 |
| [R0006](#r0006) | 구조체가 아닌 것으로 리터럴 |
| [R0007](#r0007) | (폐지) |
| [R0008](#r0008) | 반복 밖의 `break`/`continue` |
| [R0009](#r0009) | 값이 아닌 것을 값으로 씀 |
| [R0010](#r0010) | (폐지) |
| [R0011](#r0011) | 모르는 라이브러리 |
| [R0012](#r0012) | 라이브러리에 없는 함수 |
| [R0013](#r0013) | 허용 목록에 없는 함수 |
| [R0014](#r0014) | 파일 `use` (아직 없음) |
| [T0001](#t0001) | 타입이 맞지 않음 |
| [T0002](#t0002) | 리터럴이 범위를 넘음 |
| [T0003](#t0003) | 연산자를 쓸 수 없는 타입 |
| [T0004](#t0004) | 인자 개수가 다름 |
| [T0005](#t0005) | 변환·출력할 수 없는 값 |
| [T0006](#t0006) | 없는 메서드 |
| [T0007](#t0007) | 없는 필드 |
| [T0008](#t0008) | 인덱스를 쓸 수 없는 값 |
| [T0009](#t0009) | `[]`의 원소 타입을 알 수 없음 |
| [T0010](#t0010) | `try`가 없음 |
| [T0011](#t0011) | 필요 없는 `try` |
| [T0012](#t0012) | 빠진 필드 |
| [T0013](#t0013) | 필드를 두 번 씀 |
| [T0014](#t0014) | `or` 없는 `try`의 자리 |
| [T0015](#t0015) | `or { }`의 자리 |
| [T0016](#t0016) | 한 식에 `try` 둘 |
| [T0017](#t0017) | `Fail(...)`의 자리 |
| [T0018](#t0018) | 반환하지 않는 경로 |
| [T0019](#t0019) | `return` 값이 맞지 않음 |
| [T0020](#t0020) | Drop 값의 복사 |
| [T0021](#t0021) | `Main`의 모양 |
| [T0022](#t0022) | 대입·해제할 수 없는 대상 |
| [T0023](#t0023) | 소유 값을 `=`로 받음 |
| [T0024](#t0024) | 소유하지 않는 값에 `<-`/`free` |
| [T0025](#t0025) | `<-`로 옮길 수 없는 값 |
| [T0026](#t0026) | `Drop`의 모양 |
| [T0027](#t0027) | 반복 변수에 대입 |
| [T0028](#t0028) | 자기 자신을 품는 구조체 |
| [T0029](#t0029) | 소유 결과를 버림 |
| [O0001](#o0001) | 옮기거나 해제한 변수를 씀 |
| [O0002](#o0002) | 소유권을 받는 매개변수에 `<-`가 없음 |
| [O0003](#o0003) | 빌리는 매개변수에 `<-` |
| [O0004](#o0004) | 필드·원소만 옮김 |
| [O0005](#o0005) | 소유하지 않는 매개변수에 `<-` |
| [O0006](#o0006) | `<-` 인자로 넘길 수 없는 값 |
| [O0007](#o0007) | 표시 없이 소유 값을 칸에 넣음 |
| [O0008](#o0008) | 소유하지 않는 값에 `<-` |
| [O0010](#o0010) | 빌린 매개변수를 바꿈 |
| [O0011](#o0011) | 빌린 값이나 일부분을 반환 |
| [O0012](#o0012) | 빌린 매개변수를 옮기거나 해제 |
| [O0013](#o0013) | `mut`이 아닌 메서드에서 필드를 바꿈 |
| [O0020](#o0020) | 바꾼 뒤에 실패할 수 있음 |
| [W0001](#w0001) | 바꾸지 않는 깊은 복사 (경고) |

## L: 글자 읽기 (lex)

### L0001

**허용하지 않는 글자**. 이름과 기호에 쓸 수 없는 글자가 있습니다. 이름은 ASCII 영문자, 숫자, `_`만 씁니다. 한글은 문자열과 주석 안에서만 쓸 수 있습니다.

```bibian
void Main() {
    int 점수 = 1
}
```

```text
example.bbn:2:9: error[L0001]: unexpected character U+C810; names use only ASCII letters, digits and '_'
```

**고치는 법:** 이름을 영문으로 바꾸세요. 예: `int score = 1`

### L0002

**닫히지 않은 문자열**. 문자열이 같은 줄에서 `"`로 닫히지 않았습니다. 문자열은 여러 줄에 걸칠 수 없습니다.

```bibian
void Main() {
    str s = "hello
}
```

```text
example.bbn:2:13: error[L0002]: unterminated string; close it with '"' on the same line
```

**고치는 법:** 같은 줄에서 `"`로 닫으세요. 줄바꿈은 `\n`으로 씁니다.

### L0003

**잘못된 숫자**. 숫자 표기가 잘못됐습니다. `_`는 숫자와 숫자 사이에만 쓸 수 있습니다.

```bibian
void Main() {
    int n = 1__000
}
```

```text
example.bbn:2:13: error[L0003]: invalid number '1__000'; put '_' only between digits
```

**고치는 법:** `1_000`처럼 숫자 사이에 `_` 하나만 쓰세요.

### L0004

**문자 리터럴이 한 바이트가 아님**. `' '` 안에는 1바이트 글자 하나만 들어갑니다. 한글처럼 여러 바이트인 글자는 넣을 수 없습니다.

```bibian
void Main() {
    u8 c = '가'
}
```

```text
example.bbn:2:12: error[L0004]: character literal must be a single byte; use a string literal instead
```

**고치는 법:** 문자열 `"가"`를 쓰세요.

### L0005

**빈 문자 리터럴**. `''` 안에 글자가 없습니다.

```bibian
void Main() {
    u8 c = ''
}
```

```text
example.bbn:2:12: error[L0005]: empty character literal; write one character between the quotes
```

**고치는 법:** 글자 하나를 넣으세요. 예: `' '`

### L0006

**알 수 없는 이스케이프**. 지원하지 않는 `\` 이스케이프입니다.

```bibian
void Main() {
    str s = "a\qb"
}
```

```text
example.bbn:2:15: error[L0006]: unknown escape '\q'; use \n, \t, \r, \\, \', \" or \0
```

**고치는 법:** `\n`, `\t`, `\r`, `\\`, `\'`, `\"`, `\0` 중 하나를 쓰세요.

### L0007

**닫히지 않은 문자 리터럴**. `'`로 시작한 문자 리터럴이 닫히지 않았습니다.

```bibian
void Main() {
    u8 c = 'a
}
```

```text
example.bbn:2:12: error[L0007]: unterminated character literal; close it with '''
```

**고치는 법:** `'a'`처럼 닫으세요.

## P: 문법 (parse)

### P0001

**매개변수 목록이 닫히지 않음**. 함수 선언의 매개변수 목록 뒤에 `)`가 없습니다.

```bibian
void F(int a {
}
```

```text
example.bbn:1:14: error[P0001]: expected ')' after parameters
```

**고치는 법:** `void F(int a) {`처럼 `)`로 닫으세요.

### P0002

**필드 타입이 없음**. 구조체 필드에 타입이 없습니다. bibian은 타입을 추론하지 않으므로 필드마다 타입을 씁니다.

```bibian
struct S {
    name
}
```

```text
example.bbn:2:5: error[P0002]: expected a field type before 'name'; write '<type> name'
```

**고치는 법:** `str name`처럼 타입을 앞에 쓰세요.

### P0003

**`(`가 없음**. `if`, `loop`, `free`, `Fail` 뒤에는 괄호가 필요합니다.

```bibian
void Main() {
    if true {
    }
}
```

```text
example.bbn:2:8: error[P0003]: expected '(' after 'if'
```

**고치는 법:** `if (true) {`처럼 조건을 괄호로 감싸세요.

### P0004

**`)`가 없음**. 인자 목록, 조건, 묶음 괄호가 닫히지 않았습니다.

```bibian
void Main() {
    int a = (1 + 2
}
```

```text
example.bbn:2:19: error[P0004]: expected ')'
```

**고치는 법:** 짝이 맞게 `)`를 쓰세요.

### P0005

**이름이 필요함**. 구조체, 함수, 매개변수, 필드, 메서드, 반복 변수, 라이브러리 이름이 와야 할 자리에 다른 것이 있습니다.

```bibian
struct {
}
```

```text
example.bbn:1:8: error[P0005]: expected a struct name
```

**고치는 법:** 이름을 쓰세요. 예: `struct Point {`

### P0006

**`{` 또는 `}`가 없음**. 블록, 구조체, 구조체 리터럴, `use` 목록의 중괄호가 맞지 않습니다.

```bibian
void Main()
```

```text
example.bbn:1:12: error[P0006]: expected '{'
```

**고치는 법:** `void Main() {`처럼 블록을 여세요.

### P0007

**타입이 필요함**. 타입이 와야 할 자리에 다른 것이 있거나, `void`를 반환 타입이 아닌 곳에 썼습니다.

```bibian
void F(void a) {
}
```

```text
example.bbn:1:8: error[P0007]: 'void' can only be a return type
```

**고치는 법:** `void`는 반환 타입에만 씁니다. 매개변수에는 `int`, `str` 같은 타입을 쓰세요.

### P0008

**식이 필요함**. 값이 와야 할 자리에 값이 아닌 것이 있습니다.

```bibian
void Main() {
    int a = )
}
```

```text
example.bbn:2:13: error[P0008]: expected an expression
```

**고치는 법:** 값을 쓰세요. 예: `int a = 0`

### P0009

**문장·선언이 끝나지 않음**. 한 줄에 문장이 둘 이상 있거나, 선언에 초기값이 없습니다. bibian은 줄바꿈으로 문장을 끝내고, 모든 변수는 선언할 때 값을 줍니다.

```bibian
void Main() {
    int a
}
```

```text
example.bbn:2:10: error[P0009]: expected '=' or '<-' with an initial value
```

**고치는 법:** `int a = 0`처럼 초기값을 주세요. 문장은 한 줄에 하나씩 씁니다.

### P0010

**문장이 될 수 없는 식**. 호출과 대입만 문장이 될 수 있습니다. 계산만 하고 버리는 식은 실수일 가능성이 큽니다. `a == b`는 `a = b`의 오타로 보고 안내합니다.

```bibian
void Main() {
    int a = 1
    int b = 2
    a == b
}
```

```text
example.bbn:4:5: error[P0010]: only calls and assignments can be statements; did you mean 'a = b'?
```

**고치는 법:** 대입이면 `a = b`, 비교면 `if (a == b)`처럼 쓰세요.

### P0011

**`try` 뒤에 호출이 없음**. `try`는 실패할 수 있는 호출 앞에만 씁니다.

```bibian
void Main() {
    int a = try 1
}
```

```text
example.bbn:2:13: error[P0011]: 'try' must be followed by a call
```

**고치는 법:** `try F()`처럼 호출 앞에 쓰세요.

### P0012

**부를 수 없는 것을 호출**. 이름이나 메서드만 호출할 수 있습니다.

```bibian
void Main() {
    int a = (1)(2)
}
```

```text
example.bbn:2:16: error[P0012]: only names and methods can be called
```

**고치는 법:** 함수 이름으로 호출하세요.

### P0013

**최상위에 올 수 없는 것**. 파일 최상위에는 `use`, 구조체, 함수만 올 수 있습니다. 전역 변수는 없습니다.

```bibian
int x = 1
```

```text
example.bbn:1:7: error[P0013]: expected '(' after the function name; only functions and structs can be declared at top level
```

**고치는 법:** 값은 함수 안에서 선언하세요.

### P0014

**`else` 위치**. `else`는 앞 블록의 `}`와 같은 줄에 써야 합니다. 줄바꿈이 문장을 끝내기 때문입니다.

```bibian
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

**고치는 법:** `} else {`처럼 같은 줄에 쓰세요.

### P0015

**필드 이름 뒤 `:`가 없음**. 구조체 리터럴은 `이름: 값` 형태입니다.

```bibian
struct P {
    int x
}

void Main() {
    P p = P{x 1}
}
```

```text
example.bbn:6:15: error[P0015]: expected ':' after the field name
example.bbn:7:1: error[P0013]: expected a function or struct declaration
```

**고치는 법:** `P{x: 1}`처럼 쓰세요.

### P0016

**`]`가 없음**. 인덱스나 배열 리터럴이 닫히지 않았습니다.

```bibian
void Main() {
    int[] xs = [1, 2
}
```

```text
example.bbn:3:1: error[P0016]: expected ']' to close the array
```

**고치는 법:** `[1, 2]`처럼 닫으세요.

### P0017

**잘못된 `loop`**. `loop` 뒤에는 `(조건)` 또는 `range(...)`가 옵니다.

```bibian
void Main() {
    loop {
    }
}
```

```text
example.bbn:2:10: error[P0017]: expected 'loop range(int i = 0 until n) { }' or 'loop (condition) { }'
```

**고치는 법:** `loop (조건) { }` 또는 `loop range(int i = 0 until n) { }`를 쓰세요. 무한 반복은 `loop (true) { }`입니다.

### P0018

**필드에 `mut`**. `mut`는 객체를 수정하는 메서드에만 붙입니다.

```bibian
struct S {
    mut int x
}
```

```text
example.bbn:2:5: error[P0018]: 'mut' can only mark a method
```

**고치는 법:** `mut`를 지우세요.

### P0019

**잘못된 범위 반복**. `loop range(타입 이름 = 시작 until 끝)` 형태가 아닙니다.

```bibian
void Main() {
    loop range(int i = 0, 3) {
    }
}
```

```text
example.bbn:2:25: error[P0019]: expected 'until' and an end value; write 'loop range(int i = 0 until n) { }'
```

**고치는 법:** `loop range(int i = 0 until 3) { }`처럼 쓰세요. `until`은 끝 값을 포함하지 않습니다.

### P0020

**`use` 위치**. `use`는 파일 맨 위, 다른 선언보다 먼저 씁니다. 파일 첫머리만 보고 무엇을 쓰는지 알 수 있게 하기 위해서입니다.

```bibian
void Main() {
}

use std.io
```

```text
example.bbn:4:1: error[P0020]: 'use' must come before other declarations; move it to the top
```

**고치는 법:** `use` 줄을 파일 맨 위로 옮기세요.

### P0021

**빈 `use` 목록**. `{}` 목록이 비었습니다. 빈 목록은 아무것도 허용하지 않으므로 실수로 봅니다.

```bibian
use std.io {}
```

```text
example.bbn:1:13: error[P0021]: empty list; remove '{}' to use the whole library
```

**고치는 법:** 전체를 쓰려면 `use std.io`, 일부만 쓰려면 `use std.io { PrintLn }`처럼 쓰세요.

### P0022

**`or` 블록에 이름**. `or` 블록은 실패에 이름을 붙이지 않습니다. 블록 안에는 어떤 문장이든 쓸 수 있습니다.

```bibian
int | Fail Two() {
    return 2
}

void Main() {
    int n = 0
    n = try Two() or e {
        n = 1
    }
}
```

```text
example.bbn:7:22: error[P0022]: 'or' block takes no name; write 'or { ... }'
```

**고치는 법:** 이름을 지우고 `or { ... }`로 쓰세요.

### P0023

**중첩이 너무 깊음**. 블록, 괄호, 단항 연산자, 이어지는 이항 연산(`a + b + c ...`의 고리 하나마다)이 1000단계를 넘었습니다. 이보다 깊으면 컴파일러의 스택이 넘칠 수 있어 막습니다.

```text
example.bbn:4:4009: error[P0023]: nesting is too deep (more than 1000 levels); split the expression or block
```

**고치는 법:** 긴 식은 중간 결과를 변수에 나눠 담고, 깊은 블록은 함수로 나누세요.

## R: 이름 찾기 (resolve)

### R0001

**이미 있는 이름**. 같은 이름을 다시 선언했습니다. bibian은 바깥 이름을 가리는 선언도 금지합니다. 어느 쪽을 말하는지 코드만 보고 알 수 있게 하기 위해서입니다. 내장 이름(`int`, `ToInt` 등)이나 이미 쓴 `use`도 해당합니다.

```bibian
void Main() {
    int count = 0
    if (true) {
        int count = 1
    }
}
```

```text
example.bbn:4:13: error[R0001]: 'count' is already declared at 2:9; choose another name
```

**고치는 법:** 다른 이름을 쓰세요.

### R0002

**모르는 이름**. 선언되지 않은 이름입니다. 비슷한 이름이 있으면 함께 제안합니다. 라이브러리 함수를 `use` 없이 쓰면 어느 라이브러리인지 알려 줍니다.

```bibian
void Main() {
    int count = 0
    cuont = 1
}
```

```text
example.bbn:3:5: error[R0002]: unknown name 'cuont'; did you mean 'count'?
```

**고치는 법:** 제안된 이름으로 고치거나, 먼저 선언하세요.

### R0003

**`Main` 함수가 없음**. 프로그램은 `Main` 함수에서 시작합니다.

```bibian
int Add(int a, int b) {
    return a + b
}
```

```text
example.bbn:1:1: error[R0003]: program has no 'Main' function; add 'void Main() { }'
```

**고치는 법:** `void Main() { }`을 추가하세요.

### R0004

**모르는 타입**. 타입 자리에 선언되지 않은 이름이나 타입이 아닌 이름이 있습니다.

```bibian
void Main() {
    Point p = 1
}
```

```text
example.bbn:2:5: error[R0004]: unknown type 'Point'
```

**고치는 법:** `struct Point { ... }`를 선언하거나 맞는 타입 이름을 쓰세요.

### R0005

**함수가 아닌 것을 호출**. 변수, 구조체, 타입 이름을 함수처럼 불렀습니다. 변환은 `ToInt(x)` 같은 함수로 합니다.

```bibian
void Main() {
    int a = int(2.5)
}
```

```text
example.bbn:2:13: error[R0005]: 'int' is a type, not a function; convert with 'ToInt(x)'
```

**고치는 법:** `ToInt(2.5)`처럼 변환 함수를 쓰세요. 구조체는 `S{...}`로 만듭니다.

### R0006

**구조체가 아닌 것으로 리터럴**. `이름{...}`의 이름이 구조체가 아닙니다.

```bibian
void Main() {
    int x = 1
    int y = x{a: 1}
}
```

```text
example.bbn:3:13: error[R0006]: 'x' is not a struct
```

**고치는 법:** 구조체 이름을 쓰세요.

### R0007

**(폐지)**. `loop.index`가 없어지면서 쓰이지 않습니다.

### R0008

**반복 밖의 `break`/`continue`**. `break`와 `continue`는 반복 안에서만 씁니다.

```bibian
void Main() {
    break
}
```

```text
example.bbn:2:5: error[R0008]: 'break' must be inside a loop
```

**고치는 법:** 반복 안으로 옮기거나 지우세요.

### R0009

**값이 아닌 것을 값으로 씀**. 함수, 구조체, 타입, 라이브러리 이름을 값처럼 썼습니다.

```bibian
int F() {
    return 1
}

void Main() {
    int a = F
}
```

```text
example.bbn:6:13: error[R0009]: 'F' is a function, not a value; call it with 'F(...)'
```

**고치는 법:** 함수는 `F()`처럼 호출하세요.

### R0010

**(폐지)**. `defer`가 없어지면서 쓰이지 않습니다.

### R0011

**모르는 라이브러리**. 없는 라이브러리를 `use` 했습니다. 메시지에 쓸 수 있는 라이브러리 목록이 나옵니다.

```bibian
use std.net

void Main() {
}
```

```text
example.bbn:1:1: error[R0011]: unknown library; available: std.io, std.fs
```

**고치는 법:** 목록에 있는 라이브러리를 쓰세요.

### R0012

**라이브러리에 없는 함수**. 그 라이브러리에 없는 함수를 목록에 넣었거나 불렀습니다.

```bibian
use std.io { Read }

void Main() {
}
```

```text
example.bbn:1:14: error[R0012]: 'std.io' has no function 'Read'
```

**고치는 법:** 라이브러리 참조 문서에서 함수 이름을 확인하세요.

### R0013

**허용 목록에 없는 함수**. `use std.io { ... }` 목록에 넣지 않은 함수를 불렀습니다.

```bibian
use std.io { PrintLn }

void Main() {
    io.Print("a")
}
```

```text
example.bbn:4:5: error[R0013]: 'Print' is not in the list of 'use std.io { ... }'; add it to the list
```

**고치는 법:** 목록에 추가하세요: `use std.io { PrintLn, Print }`.

### R0014

**파일 `use` (아직 없음)**. `use "file.bbn"`은 v0.2에서 지원합니다.

```bibian
use "util.bbn"

void Main() {
}
```

```text
example.bbn:1:1: error[R0014]: using files is not supported yet (planned for v0.2)
```

**고치는 법:** 지금은 한 파일에 모두 쓰세요.

## T: 타입 (types)

### T0001

**타입이 맞지 않음**. 값의 타입이 그 자리의 타입과 다릅니다. 암묵 변환은 없습니다. 숫자끼리면 변환 함수를, `float` 자리의 정수 리터럴이면 `1.0` 표기를 안내합니다. 반복 변수 타입이 `int`/`u8`이 아닐 때도 이 코드입니다.

```bibian
void Main() {
    u8 c = 'a'
    int n = 2 * c
}
```

```text
example.bbn:3:17: error[T0001]: cannot use 'u8' as 'int'; convert with 'ToInt(c)'
```

**고치는 법:** 안내된 변환 함수를 쓰세요. 예: `2 * ToInt(c)`

### T0002

**리터럴이 범위를 넘음**. 정수 리터럴이 그 타입에 들어가지 않습니다.

```bibian
void Main() {
    u8 big = 300
}
```

```text
example.bbn:2:14: error[T0002]: integer literal 300 does not fit in 'u8' (0 to 255)
```

**고치는 법:** 범위 안의 값을 쓰거나 `int`를 쓰세요.

### T0003

**연산자를 쓸 수 없는 타입**. 그 타입에는 그 연산자가 없습니다. 예: `%`는 실수에 없음, `-`는 부호 없는 정수(`u8`~`u64`)에 없음, `==`는 구조체·배열에 없음, `+`로 문자열을 잇지 않음(숨은 할당).

```bibian
void Main() {
    float f = 5.0 % 2.0
}
```

```text
example.bbn:2:15: error[T0003]: operator '%' cannot be used on 'float'
```

**고치는 법:** 맞는 타입으로 변환하거나 다른 방법을 쓰세요.

### T0004

**인자 개수가 다름**. 함수가 받는 인자 수와 넘긴 인자 수가 다릅니다.

```bibian
int Add(int a, int b) {
    return a + b
}

void Main() {
    int n = Add(1)
}
```

```text
example.bbn:6:13: error[T0004]: 'Add' takes 2 arguments, but 1 was given
```

**고치는 법:** 인자 수를 맞추세요.

### T0005

**변환·출력할 수 없는 값**. 변환 함수(`ToInt`, `ToI32` 등)에 숫자가 아닌 값을 넘겼거나, `Print`/`PrintLn`에 출력할 수 없는 값(구조체, 배열)을 넘겼습니다.

```bibian
void Main() {
    int n = ToInt("5")
}
```

```text
example.bbn:2:19: error[T0005]: 'ToInt' cannot convert 'str'; it takes a number
```

**고치는 법:** 숫자를 넘기세요. 구조체는 필드를 하나씩 출력하세요.

### T0006

**없는 메서드**. 그 타입에 그 메서드가 없습니다.

```bibian
void Main() {
    int[] xs = []
    xs.Pop()
}
```

```text
example.bbn:3:5: error[T0006]: 'int[]' has no method 'Pop'
```

**고치는 법:** 언어 핵심 참조 문서에서 메서드를 확인하세요.

### T0007

**없는 필드**. 그 타입에 그 필드가 없거나, 메서드를 필드처럼 썼습니다.

```bibian
void Main() {
    str s = "a"
    int n = s.size
}
```

```text
example.bbn:3:13: error[T0007]: 'str' has no field 'size'
```

**고치는 법:** `s.ByteLen()`처럼 맞는 필드나 메서드를 쓰세요.

### T0008

**인덱스를 쓸 수 없는 값**. 배열만 `[i]`로 접근합니다. 문자열은 `ByteAt(i)`를 씁니다.

```bibian
void Main() {
    str s = "a"
    u8 c = s[0]
}
```

```text
example.bbn:3:12: error[T0008]: cannot index 'str'; use 's.ByteAt(i)'
```

**고치는 법:** `s.ByteAt(0)`을 쓰세요.

### T0009

**`[]`의 원소 타입을 알 수 없음**. 빈 배열 리터럴은 기대 타입이 있는 자리에서만 씁니다(타입 추론 없음).

```bibian
use std.io

void Main() {
    io.PrintLn([])
}
```

```text
example.bbn:4:16: error[T0009]: cannot tell the element type of '[]'; declare a variable first, e.g. 'int[] xs = []'
```

**고치는 법:** `int[] xs = []`처럼 변수로 먼저 선언하세요.

### T0010

**`try`가 없음**. 실패할 수 있는 호출(`T | Fail`)에는 `try`가 필요합니다.

```bibian
use std.fs

void Main() {
    str t <- fs.ReadFile("a.txt")
}
```

```text
example.bbn:4:14: error[T0010]: 'fs.ReadFile' can fail; write 'try fs.ReadFile(...)'
```

**고치는 법:** `try fs.ReadFile(...)`처럼 쓰고, 실패 처리(`or`)를 정하세요.

### T0011

**필요 없는 `try`**. 실패하지 않는 호출에 `try`를 붙였습니다.

```bibian
void Main() {
    int[] xs = []
    int n = try xs.Len()
}
```

```text
example.bbn:3:13: error[T0011]: 'Len' cannot fail; remove 'try'
```

**고치는 법:** `try`를 지우세요.

### T0012

**빠진 필드**. 구조체 리터럴에서 필드를 빠뜨렸습니다. 기본값은 없습니다.

```bibian
struct P {
    int x
    int y
}

void Main() {
    P p = P{x: 1}
}
```

```text
example.bbn:7:11: error[T0012]: missing field 'y'; every field of 'P' must be given
```

**고치는 법:** 모든 필드를 쓰세요. 예: `P{x: 1, y: 0}`

### T0013

**필드를 두 번 씀**. 구조체 리터럴에 같은 필드가 두 번 있습니다.

```bibian
struct P {
    int x
}

void Main() {
    P p = P{x: 1, x: 2}
}
```

```text
example.bbn:6:19: error[T0013]: field 'x' is given twice
```

**고치는 법:** 하나만 남기세요.

### T0014

**`or` 없는 `try`의 자리**. `or` 없는 `try`는 실패를 위로 넘기므로, 함수가 `... | Fail`을 반환해야 합니다.

```bibian
use std.fs

void Main() {
    str t <- try fs.ReadFile("a.txt")
}
```

```text
example.bbn:4:14: error[T0014]: 'try' without 'or' needs a function that returns '... | Fail'; add 'or <value>' or make 'Main' return 'void | Fail'
```

**고치는 법:** `or <값>` / `or { }`로 처리하거나, 함수를 `void | Fail Main()`처럼 바꾸세요.

### T0015

**`or { }`의 자리**. `or { }`는 문장이나 대입에서만 씁니다. 선언에서 실패하면 변수 값이 정해지지 않기 때문입니다.

```bibian
int | Fail Two() {
    return 2
}

void Main() {
    int n = try Two() or {
    }
}
```

```text
example.bbn:6:13: error[T0015]: 'or { }' can only be used in a statement or an assignment; use 'or <value>' here
```

**고치는 법:** 선언에서는 `or <값>`을 쓰거나, 먼저 선언한 뒤 대입하세요.

### T0016

**한 식에 `try` 둘**. 한 식에는 `try`를 하나만 씁니다. 어느 쪽이 실패했는지 분명하게 하기 위해서입니다.

```bibian
int | Fail Two() {
    return 2
}

void | Fail Main() {
    int n = try Two() + try Two()
}
```

```text
example.bbn:6:25: error[T0016]: only one 'try' per expression; split it into two statements
```

**고치는 법:** 두 문장으로 나누세요.

### T0017

**`Fail(...)`의 자리**. `Fail(...)`은 `... | Fail` 함수의 `return`에서만 씁니다.

```bibian
void Main() {
    str s = "x"
    int n = ToInt(Fail(s))
}
```

```text
example.bbn:3:19: error[T0017]: 'Fail(...)' can only be returned from a function that returns '... | Fail'
```

**고치는 법:** `return Fail("이유")`로 쓰세요.

### T0018

**반환하지 않는 경로**. 값을 반환하는 함수의 어떤 경로가 `return` 없이 끝납니다.

```bibian
int Sign(int a) {
    if (a > 0) {
        return 1
    }
}

void Main() {
}
```

```text
example.bbn:1:5: error[T0018]: 'Sign' must return a 'int' on every path; add a 'return' at the end
```

**고치는 법:** 함수 끝에 `return`을 추가하세요.

### T0019

**`return` 값이 맞지 않음**. 값을 반환해야 하는 함수에서 값 없이 `return`했거나, `void` 함수에서 값을 반환했습니다.

```bibian
void Main() {
    return 1
}
```

```text
example.bbn:2:12: error[T0019]: 'Main' returns nothing; remove the value
```

**고치는 법:** 반환 타입에 맞추세요.

### T0020

**Drop 값의 복사**. `Drop`이 있는 값(또는 그런 값을 품은 값)은 `=`로 복사할 수 없습니다. 같은 자원이 두 번 정리되기 때문입니다.

```bibian
struct Res {
    int handle

    mut void Drop() {
    }
}

void Main() {
    Res a = Res{handle: 1}
    Res b = a
}
```

```text
example.bbn:10:13: error[T0020]: 'Res' has Drop and cannot be copied with '='; move it with '<-'
```

**고치는 법:** `Res b <- a`로 옮기세요.

### T0021

**`Main`의 모양**. `Main`은 `void Main()` 또는 `void | Fail Main()`이어야 합니다.

```bibian
int Main() {
    return 0
}
```

```text
example.bbn:1:5: error[T0021]: 'Main' must be 'void Main()' or 'void | Fail Main()'
```

**고치는 법:** `void Main() { }`으로 바꾸세요.

### T0022

**대입·해제할 수 없는 대상**. 변수, 필드, 원소에만 대입하고, `free`는 변수에만 씁니다.

```bibian
void Main() {
    str[] xs = []
    free(xs[0])
}
```

```text
example.bbn:3:10: error[T0022]: 'free' takes a variable
```

**고치는 법:** 변수 전체를 대상으로 하세요.

### T0023

**소유 값을 `=`로 받음**. 소유 값(할당된 메모리)을 돌려주는 호출의 결과는 `<-`로 받습니다. 소유권이 넘어온다는 것을 코드에 보이게 하기 위해서입니다.

```bibian
str Name() {
    str s = "kim"
    return s
}

void Main() {
    str n = Name()
}
```

```text
example.bbn:7:13: error[T0023]: 'Name' returns an owned 'str'; receive it with '<-'
```

**고치는 법:** `str n <- Name()`으로 쓰세요.

### T0024

**소유하지 않는 값에 `<-`/`free`**. `int` 같은 값은 메모리를 소유하지 않으므로 옮기거나 해제할 것이 없습니다.

```bibian
void Main() {
    int a = 1
    int b <- a
}
```

```text
example.bbn:3:9: error[T0024]: 'int' does not own memory; use '=' instead of '<-'
```

**고치는 법:** `=`를 쓰고, `free`는 지우세요.

### T0025

**`<-`로 옮길 수 없는 값**. `<-`는 변수나 호출 결과에서만 옮깁니다. 새 값은 `=`로 만듭니다.

```bibian
void Main() {
    str s <- "a"
}
```

```text
example.bbn:2:14: error[T0025]: '<-' moves from a variable or a call result; use '=' for a new value
```

**고치는 법:** `str s = "a"`로 쓰세요.

### T0026

**`Drop`의 모양**. `Drop` 메서드는 `mut void Drop()`이어야 합니다.

```bibian
struct R {
    int h

    void Drop() {
    }
}

void Main() {
}
```

```text
example.bbn:4:10: error[T0026]: 'Drop' must be 'mut void Drop()'
```

**고치는 법:** `mut void Drop() { }`으로 바꾸세요.

### T0027

**반복 변수에 대입**. `loop range`의 반복 변수는 읽기 전용입니다. 반복 횟수가 코드에 보이는 그대로 정해지게 하기 위해서입니다.

```bibian
void Main() {
    loop range(int i = 0 until 3) {
        i = 2
    }
}
```

```text
example.bbn:3:9: error[T0027]: loop variable 'i' is read-only
```

**고치는 법:** 다른 변수를 쓰세요.

### T0028

**자기 자신을 품는 구조체**. 구조체가 필드로 자기 자신을 (직접 또는 다른 구조체를 거쳐) 품으면 크기가 끝없이 커집니다.

```bibian
struct Node {
    Node next
}

void Main() {
}
```

```text
example.bbn:2:10: error[T0028]: 'Node' contains itself through 'next'; use an array like 'Node[]'
```

**고치는 법:** 배열로 담으세요: `Node[] next`.

### T0029

**소유 결과를 버림**. 소유 값을 돌려주는 호출의 결과를 받지 않았습니다. 할당하자마자 해제하는 숨은 비용입니다.

```bibian
str Name() {
    str s = "kim"
    return s
}

void Main() {
    Name()
}
```

```text
example.bbn:7:5: error[T0029]: the result of 'Name' owns memory and would be thrown away; receive it with 'str x <- ...'
```

**고치는 법:** `str n <- Name()`처럼 받으세요. 필요 없으면 호출을 지우세요.

## O: 소유권·이동 (own)

### O0001

**옮기거나 해제한 변수를 씀**. `<-`로 옮겼거나 `free`로 해제한 변수는 새 값을 대입하기 전까지 쓸 수 없습니다. 분기 한쪽이나 이전 반복에서 옮긴 경우도 잡고, 메시지 끝에 그 사실을 붙입니다.

```bibian
use std.io

void Main() {
    str a = "hi"
    str b <- a
    io.PrintLn(a)
}
```

```text
example.bbn:6:16: error[O0001]: 'a' was moved at 5:14 and cannot be used; assign a new value first
```

**고치는 법:** 옮기기 전에 쓰거나, `a = "new"`로 새 값을 준 뒤 쓰세요.

### O0002

**소유권을 받는 매개변수에 `<-`가 없음**. 매개변수가 `T s <-`로 선언되면 호출에도 `<-`를 씁니다. 변수가 NULL이 된다는 사실이 호출 자리에 보여야 하기 때문입니다.

```bibian
void Consume(str s <-) {
}

void Main() {
    str a = "hi"
    Consume(a)
}
```

```text
example.bbn:6:13: error[O0002]: parameter 's' takes ownership; write 'Consume(<-a)'
```

**고치는 법:** `Consume(<-a)`로 쓰세요.

### O0003

**빌리는 매개변수에 `<-`**. 매개변수가 빌리기만 하는데 호출에 `<-`를 썼습니다.

```bibian
void Look(str s) {
}

void Main() {
    str a = "hi"
    Look(<-a)
}
```

```text
example.bbn:6:10: error[O0003]: parameter 's' only borrows; remove '<-'
```

**고치는 법:** `<-`를 지우세요.

### O0004

**필드·원소만 옮김**. 구조체 필드나 배열 원소만 따로 옮길 수 없습니다. 반쯤 빈 값이 생기기 때문입니다.

```bibian
struct Box {
    str name
}

void Main() {
    Box b = Box{name: "x"}
    str n <- b.name
}
```

```text
example.bbn:7:14: error[O0004]: cannot move a field or element out; move the whole value
```

**고치는 법:** 값 전체를 옮기거나, `=`로 복사하세요.

### O0005

**소유하지 않는 매개변수에 `<-`**. `int` 같은 값은 소유권이 없으므로 `<-` 매개변수가 될 수 없습니다.

```bibian
void Count(int n <-) {
}

void Main() {
}
```

```text
example.bbn:1:16: error[O0005]: 'int' does not own memory; remove '<-' from parameter 'n'
```

**고치는 법:** `<-`를 지우세요.

### O0006

**`<-` 인자로 넘길 수 없는 값**. `<-` 매개변수에는 변수나 호출 결과만 넘깁니다. 리터럴은 먼저 변수로 만들어 그 할당이 보이게 합니다.

```bibian
void Consume(str s <-) {
}

void Main() {
    Consume(<-"lit")
}
```

```text
example.bbn:5:15: error[O0006]: '<-' moves from a variable or a call result; store the value in a variable first
```

**고치는 법:** `str s = "lit"` 뒤에 `Consume(<-s)`로 쓰세요.

### O0007

**표시 없이 소유 값을 칸에 넣음**. 구조체 리터럴의 필드, 배열 리터럴의 원소, `Push`에 이름 붙은 소유 값(변수, 필드, 원소)을 넣을 때는 `<-`를 씁니다. 표시 없이 복사하거나 옮기지 않습니다.

```bibian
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

**고치는 법:** 옮기려면 `P{name: <-n}`, 복사하려면 `str c = n` 뒤에 `P{name: <-c}`로 쓰세요.

### O0008

**소유하지 않는 값에 `<-`**. 리터럴 칸이나 `Push`에서 `int` 같은 값에는 옮길 것이 없습니다.

```bibian
void Main() {
    int a = 1
    int[] xs = [<-a]
}
```

```text
example.bbn:3:17: error[O0008]: 'int' does not own memory; remove '<-'
```

**고치는 법:** `<-`를 지우세요.

### O0010

**빌린 매개변수를 바꿈**. 표시 없는 매개변수는 읽기 전용입니다. 대입, `mut` 메서드, `Push` 모두 바꾸는 것입니다.

```bibian
void Add(int[] xs) {
    xs.Push(1)
}

void Main() {
}
```

```text
example.bbn:2:5: error[O0010]: 'xs' is borrowed and cannot be modified; take ownership with 'int[] xs <-'
```

**고치는 법:** 소유권을 받으려면 `int[] xs <-`로 받고 돌려주세요. `int` 같은 값은 지역 변수에 복사해서 바꾸세요.

### O0011

**빌린 값이나 일부분을 반환**. 빌린 매개변수나 필드·원소를 그대로 돌려주면 `=` 없이 복사가 일어납니다.

```bibian
struct Box {
    str label
}

str Label(Box b) {
    return b.label
}

void Main() {
}
```

```text
example.bbn:6:12: error[O0011]: returning 'b.label' would copy it without '='; copy it first, e.g. 'str c = b.label', and return 'c'
```

**고치는 법:** `str c = b.label` 뒤에 `return c`로 쓰세요.

### O0012

**빌린 매개변수를 옮기거나 해제**. 빌린 값은 주인이 따로 있으므로 옮기거나 `free`할 수 없습니다.

```bibian
void Take(str s <-) {
}

void Pass(str s) {
    Take(<-s)
}

void Main() {
}
```

```text
example.bbn:5:12: error[O0012]: 's' is borrowed and cannot be moved; copy it first, e.g. 'str c = s'
```

**고치는 법:** 복사본을 만들어 넘기세요: `str c = s` 뒤에 `Take(<-c)`.

### O0013

**`mut`이 아닌 메서드에서 필드를 바꿈**. 객체를 바꾸는 통로는 `mut` 메서드뿐입니다. 필드 대입, `Push`, `mut` 형제 메서드 호출이 모두 해당합니다.

```bibian
struct C {
    int n

    void Inc() {
        n = n + 1
    }
}

void Main() {
}
```

```text
example.bbn:5:9: error[O0013]: 'Inc' is not a 'mut' method and cannot modify field 'n'; declare it 'mut'
```

**고치는 법:** 메서드를 `mut void Inc()`로 선언하세요.

### O0020

**바꾼 뒤에 실패할 수 있음**. `<-` 매개변수를 바꾸거나 옮긴 뒤에 `return Fail(...)`이나 `or` 없는 `try`가 있으면, 실패했을 때 호출한 쪽 값이 이미 바뀐 상태가 됩니다. 실패한 `try`는 흔적을 남기지 않아야 합니다.

```bibian
struct S {
    str name
}

S | Fail Rename(S s <-, str next) {
    s.name = next
    if (next.ByteLen() == 0) {
        return Fail("empty")
    }
    return s
}

void Main() {
}
```

```text
example.bbn:8:9: error[O0020]: 's' was changed at 6:5 and this can still fail; return Fail before changing 's'
```

**고치는 법:** 실패 검사를 먼저 하고 그 뒤에 바꾸세요.

## W: 경고 (warning)

### W0001

**바꾸지 않는 깊은 복사 (경고)**. `=`로 소유 값을 깊이 복사해 만든 지역 변수를 한 번도 바꾸지 않았습니다. 복사 비용만 들었습니다. 경고이므로 컴파일은 계속됩니다.

```bibian
use std.io

void Main() {
    str s = "a"
    str t = s
    io.PrintLn(t)
}
```

```text
example.bbn:5:13: warning[W0001]: 't' is a deep copy that is never modified; use 's' directly or pass it as an argument
```

**고치는 법:** `s`를 바로 쓰거나 함수 인자로 빌려주세요.

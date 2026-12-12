# 진단 코드

개발용 등록부입니다. 사용자용 설명(예제, 실제 출력, 고치는 법)은 [packaging/docs/ERRORS.md](../packaging/docs/ERRORS.md)에 있고, 그 예제는 테스트(docs/ERRORS)가 실제 컴파일러로 확인합니다. 코드를 추가하거나 메시지를 바꾸면 두 곳을 함께 고칩니다.

형식: `<path>:<line>:<col>: error[<CODE>]: <message>` (경고는 `warning`). 메시지는 영어이며 고칠 방법을 포함한다.

| 접두사 | 단계 |
|---|---|
| L | lex |
| P | parse |
| R | resolve |
| T | types |
| O | own (이동·빌림·실패 검사) |
| W | 경고 |

출력 규칙: 앞 단계에 오류가 있으면 뒤 단계는 돌지 않는다, 위치 순, 한 줄에 가장 먼저 찾은 오류 하나(seq 최소), 최대 50줄 + `bbnc: N more error lines not shown`, 경고는 모두 (src/base/diag.c, 사용자 설명은 packaging/docs/ERRORS.md 1절).

명령줄 오류는 코드 없이 `error: <message>` 한 줄이며 종료 코드 2.

| 코드 | 메시지 | 추가된 작업 |
|---|---|---|
| L0001 | unexpected character '...'; remove it / names use only ASCII letters, digits and '_' | 2 |
| L0002 | unterminated string; close it with '"' on the same line | 2 |
| L0003 | invalid number '...'; put '_' only between digits / hex or binary digit rules | 2, bits |
| L0004 | character literal must be a single byte; use a string literal instead | 2 |
| L0005 | empty character literal; write one character between the quotes | 2 |
| L0006 | unknown escape '\x'; use \n, \t, \r, \\, \', \" or \0 | 2 |
| L0007 | unterminated character literal; close it with ''' | 2 |
| P0001 | expected ')' after parameters | 3 |
| P0002 | expected a field type before 'x'; write '<type> x' | 3 |
| P0003 | expected '(' after 'if' / 'loop' / 'free' / 'Fail' | 4 |
| P0004 | expected ')' (after arguments, conditions, grouping) | 4 |
| P0005 | expected a name (struct, function, parameter, field, method) | 3 |
| P0006 | expected '{' or '}' (block, struct, struct literal) | 3 |
| P0007 | expected a type / 'void' can only be a return type / expected 'Fail' after '\|' | 3 |
| P0008 | expected an expression | 4 |
| P0009 | expected end of statement / declaration / member; or a declaration missing '=' / '<-' | 3 |
| P0010 | only calls and assignments can be statements[; did you mean 'a = b'?] (hint only for `a == b`) | 4 |
| P0011 | 'try' must be followed by a call | 4 |
| P0012 | only names and methods can be called | 4 |
| P0013 | expected a function or struct declaration | 3 |
| P0014 | 'else' must be on the same line as '}' | 4 |
| P0015 | expected ':' after the field name | 4 |
| P0016 | expected ']' | 4 |
| P0017 | expected 'loop range(int i = 0 until n) { }' or 'loop (condition) { }' | 4 |
| P0018 | 'mut' can only mark a method | 3 |
| P0019 | expected '=' and a start value / expected 'until' and an end value; write 'loop range(int i = 0 until n) { }' | 5 |
| R0001 | 'x' is already declared at L:C; choose another name / 'x' is a built-in name; choose another name / 'x' is already a top-level function at L:C; members are used without 'self.' inside methods, so they cannot share a name with top-level names; rename one of them (같은 블록 중복과 가리기 모두) / 'std::io' is already used at L:C; keep one 'use' line | 5 |
| R0002 | unknown name 'x'[; did you mean 'y'?] / 라이브러리 함수면 add 'use std::io' and call 'io::X(...)' (이미 use했으면 call 'io::X(...)'만) / 'ToInt' was replaced by 'ToType'; write 'ToType(x, int)' | 5, totype, io-006 |
| R0003 | program has no 'Main' function; add 'void Main() { }' (위치 1:1) | 5 |
| R0004 | unknown type 'X'[; did you mean 'Y'?] / 'x' is not a type / the second argument of 'ToType' is a type | 5, totype |
| R0005 | 'x' is not a function / 'S' is a struct, not a function; create it with 'S{...}' / 'int' is a type, not a function; convert with 'ToType(x, int)' | 5, totype |
| R0006 | 'x' is not a struct (구조체 리터럴) | 5 |
| R0007 | (폐지: loop.index 제거) | 5 |
| R0008 | 'break' must be inside a loop | 5 |
| R0009 | 'F' is a function, not a value; call it with 'F(...)' (구조체·타입·라이브러리 이름도 같은 코드) | 5 |
| R0010 | (폐지: defer 제거) | 5 |
| T0001 | cannot use 'A' as 'B'[; convert with 'ToB(x)'] (숫자끼리일 때만) / float 자리 정수 리터럴은 write '1.0' / 반복 변수 타입 | 6 |
| T0002 | integer literal N does not fit in 'T' (min to max) / in 'int' | 6 |
| T0003 | operator 'op' cannot be used on 'T' | 6 |
| T0004 | 'F' takes N arguments, but M were given | 6 |
| T0005 | 'Min'/'Max' takes numbers / 'Abs' takes a signed integer or a float / 'ToType' cannot convert 'A' to 'B'[; hint] / 'ToType' cannot convert to 'T' (bool, struct, enum) / 'PrintLn' cannot print 'T' | 6, totype |
| T0006 | 'T' has no method 'm' (Append/Push/Sort/Contains/IndexOf/Len hints) / 'x' is a field of 'T', not a method | 6, append, builtins-005 |
| T0007 | 'T' has no field 'x' / 'm' is a method; call it with 'm()' | 6 |
| T0008 | cannot index 'T' (str는 'ByteAt(i)' 안내) | 6 |
| T0009 | cannot tell the element type of '[]' | 6 |
| T0010 | 'F' can fail; write 'try F(...)' / 'ToType' from 'str' to 'T' can fail when the text is not a number; write ... (or 블록을 쓸 수 있는 자리면 or (str why), 아니면 or <value>) | 6, totype-parse |
| T0011 | 'F' cannot fail; remove 'try'[ (only 'ToType' from 'str' to a number can fail)] | 6, totype-parse |
| T0012 | missing field 'x'; every field of 'S' must be given | 6 |
| T0013 | field 'x' is given twice | 6 |
| T0014 | 'try' without 'or' needs a function that returns '... \| Fail' | 6 |
| T0015 | 'or { }' can only be used in a statement, an assignment or a declaration (also 'or (str why) { }') | 6 |
| T0016 | only one 'try' per expression | 6 |
| T0017 | 'Fail(...)' can only be returned from a '... \| Fail' function | 6 |
| T0018 | 'F' must return a 'T' on every path | 6 |
| T0019 | 'F' must return a 'T' / 'F' returns nothing; remove the value | 6 |
| T0020 | 'S' has Drop and cannot be copied with '='; move it with '<-' | 6 |
| T0021 | 'Main' must be 'void Main()' or 'int Main()' (the exit code), optionally with '\| Fail' | 6, main-code |
| T0022 | cannot assign to this / 'free' takes a variable / a mutating builtin method (Append, AppendByte, Push, Sort, Pop, RemoveAt, Insert, Clear, Resize, Reverse) on a constant or a non-place | 6, append, builtins-005 |
| T0023 | 'F' returns an owned 'T'; receive it with '<-' | 6 |
| T0024 | 'T' does not own memory; use '=' instead of '<-' / 'free' is not needed | 6 |
| T0025 | '<-' moves from a variable or a call result; use '=' for a new value | 6 |
| T0026 | 'Drop' must be 'mut void Drop()' | 6 |
| T0027 | loop variable 'i' is read-only | 6 |
| T0028 | 'S' contains itself through 'f'; use an array like 'S[]' | 6 |
| T0029 | the result of 'F' owns memory and would be thrown away | 6 |
| T0030 | 'match' takes an enum or an integer value, but this is 'str' | enum, int match |
| T0034 | a constant can only use literals, other constants, enum values and operators / a constant can be a number, 'bool', 'str' or an enum | const |
| T0035 | constant 'A' depends on itself / is at the end of a chain of more than 1000 constants | const |
| T0036 | this constant overflows 'int' / division by zero in a constant / shift count must be 0 to N | const, bits |
| T0037 | in a declaration, the 'or { }' block must leave with 'return', 'break', 'continue' or 'os::Exit' | let-else |
| T0038 | 'match' on 'int' needs an 'else' case; numbers cannot all be listed | int match |
| T0039 | 'k' is not a constant; a case of 'match' on 'int' is a number, a character like 'a', or a const | int match |
| T0031 | enum 'Color' has no value 'X' (match 갈래) / a case of 'match' on enum 'Color' is one of its value names, like 'Red' | enum |
| T0032 | 'Red' is already handled at L:C (정수 match: '1 is already handled at L:C') | enum, int match |
| T0033 | 'match' does not handle 'Green', 'Blue'; add them or an 'else' (5개까지, 나머지는 'and N more') | enum |
| P0020 | 'use' must come before other declarations; move it to the top | 6+ |
| P0021 | empty list; remove '{}' to use the whole library | 6+ |
| P0022 | to read the failure reason write 'or (str e) { ... }' | 7+, why |
| P0023 | nesting is too deep (more than 1000 levels); split the expression or block | 6+ |
| P0024 | library paths use '::'; write 'use std::io' / expected '(' or '{' after 'io::F' / only a library name can come before '::' | 0.0.3 |
| P0025 | 'pub' can only mark a function or a struct / 'pub' cannot mark a member / 'use' cannot be inside 'pubSOF' ... 'pubEOF' | 0.0.3-alpha.2 |
| P0026 | a public region is already open / 'pubEOF' has no 'pubSOF' before it / 'pubSOF' and 'pubEOF' go at the top level | 0.0.3-alpha.2 |
| P0027 | 'pubSOF' is never closed; add 'pubEOF' after the last public declaration | 0.0.3-alpha.2 |
| P0028 | an enum needs at least one value / expected a value name in the enum / expected ',' between enum values | enum |
| P0031 | the failure reason is a 'str' / write the type of the failure reason / expected '{' after 'or (str why)' | why |
| P0030 | a constant needs '=' and a value / 'const' goes at the top level, outside functions | const |
| P0029 | 'else' must be the last case / 'match' needs at least one case / put each case on its own line / expected a value name or 'else' / expected '{' to start the case | enum |
| R0011 | unknown library; available: std::fs, std::io, std::text | 6+ |
| R0012 | 'std::io' has no function 'X' / library 'geo' (lib/geo.bbn) has no function 'X' (struct, 목록 항목) | 6+ |
| R0013 | 'X' is not in the list of 'use std::io { ... }' / 'use "geo.bbn" { ... }'; add it to the list | 6+ |
| R0014 | (폐지: 0.0.3-alpha.2에서 파일 라이브러리 지원) | 6+ |
| R0015 | 'io' is a library; write 'io::F(...)' (옛 표기 io.F) | 0.0.3 |
| R0016 | library 'fs' is not used; add 'use std::fs' at the top / 'std::text' is used as 't' in this file; write 't::...' / unknown library 'x'; for your own file add 'use "x.bbn"' | 0.0.3 |
| R0017 | cannot read 'lib/geo.bbn'; check the file name / ... (looked for 'dir/lib/geo.bbn'); the path is relative to this file | 0.0.3-alpha.2 |
| R0018 | 'my-lib' cannot be a library name; rename the file using letters, digits and '_' (like 'my_lib.bbn'), or name it with 'as' | 0.0.3-alpha.2 |
| R0019 | write the path relative to this file with '/' (절대 경로, '\\') / a library file must end in '.bbn' | 0.0.3-alpha.2 |
| R0020 | 'X' is not pub in 'lib/geo.bbn'; mark it 'pub' there (or put it between 'pubSOF' and 'pubEOF') | 0.0.3-alpha.2 |
| R0021 | files cannot use each other (a.bbn -> b.bbn -> a.bbn); move the shared part to another file | 0.0.3-alpha.2 |
| R0022 | only the file you run can have 'Main'; remove it from 'x.bbn' or run that file instead | 0.0.3-alpha.2 |
| R0023 | library name 'x' is already used at L:C; two libraries in one file need different names (rename one with 'as', ...) | 0.0.3-alpha.2 |
| R0024 | pub function/struct 'F' uses 'S', which is not pub; mark 'struct S' (또는 'enum S') pub too | 0.0.3-alpha.2 |
| R0025 | enum 'Color' has no value 'X'[; did you mean 'Y'?] | enum |
| (R0009/R0012/R0020/R0013 추가 문구) | 'geo::F' is a function; call it with ... / library 'geo' has no constant 'X' / 'std::io' has no function or constant 'X' | const |
| (T0022 추가 문구) | 'MAX' is a constant and cannot be changed; use a variable | const |
| O0001 | 'a' was moved/freed at L:C and cannot be used; assign a new value first[ (moved in one branch) / (moved in a previous iteration)] | 7 |
| O0002 | parameter 's' takes ownership; write 'F(<-a)' | 7 |
| O0003 | parameter 's' only borrows; remove '<-' / 'PrintLn' only borrows its arguments | 7 |
| O0004 | cannot move a field or element out; move the whole value | 7 |
| O0005 | 'int' does not own memory; remove '<-' from parameter 'n' | 7 |
| O0006 | '<-' moves from a variable or a call result; store the value in a variable first / remove '<-' here | 7, 8 |
| O0007 | 'n' would be copied without '='; write '<-n' to move it, or copy it into a variable first | 8 |
| O0008 | 'int' does not own memory; remove '<-' (리터럴 칸, Push) | 8 |
| O0010 | 's' is borrowed and cannot be modified; take ownership with 'T s <-' / parameter 'n' cannot be modified | 8 |
| O0011 | 's' is borrowed and cannot be returned / returning 'x.f' would copy it without '=' | 8 |
| O0012 | 's' is borrowed and cannot be moved / a borrowed parameter cannot be freed | 8 |
| O0013 | 'F' is not a 'mut' method and cannot modify field 'x' / call 'mut' method 'G'; declare it 'mut' | 8 |
| O0020 | 's' was changed at L:C and this can still fail; return Fail before changing 's' | 8 |
| O0021 | 'f' is a 'mut' parameter and cannot be moved; the caller still owns it | mut param |
| O0022 | parameter 'f' is 'mut' and changes the argument; write 'mut x' | mut param |
| O0023 | parameter 'f' does not change its argument; remove 'mut' | mut param |
| O0024 | 'mut' needs a variable, field or element that can be changed | mut param |
| O0025 | 'x' is passed as 'mut' and is also reached by another argument of this call / field 'x' cannot be passed as 'mut' to a method of the same value | mut param |
| W0002 | 'pub' is not needed inside 'pubSOF' ... 'pubEOF'; remove it | 0.0.3-alpha.2 |
| W0003 | every value of 'Color' is already handled, so this 'else' never runs; remove it | enum |
| W0001 | 'b' is a deep copy that is never modified; use 'x' directly or pass it as an argument | 8 |

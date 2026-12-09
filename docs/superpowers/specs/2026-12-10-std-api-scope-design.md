# 표준 API 범위: 내장, std::io, std::fs, std::text (0.0.5) 설계 초안

상태: **초안, 주인 검토 대기** (2026-12-10 01:10 KST). 표의 `[제안]`은 Claude 제안이고, 결정하면 `[결정 날짜]`로 바꾼다.

## 1. 왜

0.0.5의 목표는 "다른 언어와 비교해 모자라지 않은 표준 API"이다. 하지만 "다른 언어보다 모자란 것"만 기준으로 삼으면 목록이 끝없이 늘어난다. 그래서 함수를 더하기 전에 **모듈마다 맡는 일과 맡지 않는 일**을 먼저 고정한다. 새 함수 제안은 이 문서의 "맡는 일" 안에 들어갈 때만 심사한다.

층을 정하는 판정 순서(문법 > OS면 표준 라이브러리 > 모든 타입이면 내장 > 나머지 표준 라이브러리)는 [0.1.0 경계 문서](2026-12-07-v0.1.0-boundary-design.md) 2절을 그대로 쓴다.

## 1a. 순서 [결정 2026-12-10 01:24 KST, 주인]

한 버전에 한 층씩 넓힌다: **0.0.5 내장 → 0.0.6 `std::io` → 0.0.7 `std::fs` → 0.0.8 `std::text`**. 각 버전은 그 층의 표(3~6절)를 결정·구현·문서화하고 끝낸다.

## 2. 모든 API에 공통인 규칙

| 규칙 | 내용 |
|---|---|
| 실패 | GRAMMAR 13절의 3분류. 부르는 쪽이 막을 수 있는 잘못은 실행 중 오류, OS나 바깥 데이터 사정은 `\| Fail`. `-1` 같은 특별한 값은 쓰지 않는다. 실행 중 오류를 피하도록 `bool` 확인 함수를 짝으로 둔다 |
| 비용 표시 | 문서의 함수마다 **할당 여부와 시간 복잡도**를 적는다. 새 `str`이나 배열을 돌려주면 `<-`로 받는다 |
| 위치 | 문자열 위치는 바이트. UTF-8 글자 중간을 자르면 실행 중 오류 |
| 인자 | 인자는 빌림(읽기 전용). 내용을 바꾸는 것은 받는 값의 `mut` 메서드(`s.Append`, `xs.Push`)뿐 |
| 이름 | PascalCase 동사·명사. 같은 일을 하는 두 번째 이름(별칭)은 두지 않는다 |
| 대소문자, 공백 | 대소문자 변환과 공백 판정은 ASCII만. 유니코드 규칙(로케일, 정규화)은 다루지 않는다 |
| 서식 | `printf` 같은 서식 문자열은 두지 않는다. 형식이 문자열 안에 숨어 타입 검사가 약해지기 때문이다. 작은 함수로 나눈다 |

## 3. 내장 (use 없이)

**맡는 일:** 모든 타입에 대해 동작해야 해서 bibian 시그니처로 쓸 수 없는 것(제네릭 대용), 그리고 `str`·배열의 내부 표현을 직접 바꾸는 기본 연산.
**맡지 않는 일:** OS를 건드리는 것(→ 표준 라이브러리), 문자열 알고리즘(검색·나누기 등 → `std::text`), 수학 함수(→ `std::math`).
**들어오는 조건:** "왜 bibian 함수로 못 쓰는가"를 한 줄로 적을 수 있어야 한다.

| 이름 | 시그니처 | 비용 | 상태 | 왜 내장인가 |
|---|---|---|---|---|
| `ToType` | `ToType(값, 타입)` (str → 숫자는 `try`) | 없음 / str이면 할당 | 있음 | 두 번째 인자가 타입 |
| `Min`, `Max`, `Abs` | 같은 숫자 타입 | 없음 | 있음 | 모든 숫자 타입 |
| `Clamp` | `Clamp(x, lo, hi)` 같은 숫자 타입, `lo > hi`면 실행 중 오류 | 없음 | [제안] | 모든 숫자 타입 |
| `xs.Len()` `Push` `Pop` `RemoveAt` `Sort` | | | 있음 | 모든 `T` |
| `xs.Insert(i, v)` | 순서 유지, 0..Len 밖이면 실행 중 오류 | O(n), 늘어날 때 할당 | [제안] | 모든 `T` |
| `xs.Clear()` | 원소 모두 해제(Drop), 용량은 유지 | O(n) | [제안] | 모든 `T` |
| `xs.Resize(n, v)` | 늘리면 `v`의 복사로 채움, 줄이면 뒤를 해제 | O(n), 할당 | [제안] | 모든 `T`. 격자·표를 만들 때 반복문 Push를 대신함 |
| `xs.Contains(v)`, `xs.IndexOf(v)` | `==`가 되는 원소 타입만(숫자, bool, str, enum). 구조체 배열은 컴파일 오류. `IndexOf`는 없으면 실행 중 오류 | O(n) | [제안] | 모든 `T` |
| `xs.Reverse()` | 제자리 | O(n) | [제안] | 모든 `T` |
| `s.ByteLen()` `ByteAt` `Append` | | | 있음 | 내부 표현 |
| `s.AppendByte(b)` | `u8` 하나를 붙임 | 늘어날 때 할당 | [제안] | 내부 표현. 지금은 바이트로 str을 만들 방법이 없다 (`ToType('a', str)`은 `"97"`) |

넣지 않는 것: 배열 `Slice`/`Copy` 범위 복사(필요가 증명되면), `Map`/`Filter`(함수 값이 없다), `SwapRemove`, `Take`.

## 4. std::io — 표준 입출력 스트림

**맡는 일:** 프로그램의 표준 입력, 표준 출력, 표준 오류. 텍스트 줄 단위.
**맡지 않는 일:** 파일(→ `fs`), 터미널 제어(raw 모드, 커서, 색, 키 입력 → 나중의 `std::term`), 서식(→ `text`), 바이너리 입력.
**실패:** 입력이 끝났는데 읽으면 실행 중 오류(`AtEnd()`로 먼저 확인). 출력 쓰기 오류는 무시한다 (C, Go의 `fmt.Println` 기본 동작과 같음).

| 이름 | 시그니처 | 비용 | 상태 |
|---|---|---|---|
| `Print`, `PrintLn` | 가변 인자 (숫자, bool, str, enum) | 버퍼 출력 | 있음 |
| `EPrint`, `EPrintLn` | 같은 인자, 표준 오류로 | 버퍼 없음 | [제안] |
| `Flush` | `void Flush()` 표준 출력을 바로 내보냄 | 시스템 호출 | [제안] |
| `Scan` | `str Scan()` 한 줄 (줄바꿈 뺌, CRLF 처리) | 할당 | 있음 |
| `AtEnd` | `bool AtEnd()` | 한 줄 미리 읽기 | 있음 |
| `ReadAll` | `str ReadAll()` 남은 입력 전부. 끝이면 `""` | 할당 | [제안] |

## 5. std::fs — 파일 시스템

**맡는 일:** 경로로 가리키는 파일·디렉터리 전체 단위 작업 (통째로 읽기·쓰기, 만들기, 지우기, 이름 바꾸기, 목록).
**맡지 않는 일:** 파일 핸들·스트림(열어 두고 조금씩 읽기 → 0.2, `Drop` 타입으로), 존재 확인 `Exists`(거절됨: 확인과 사용 사이에 상태가 바뀜. `or (str why)`로 처리), 경로 문자열 조작(→ 4번 결정), 권한·시간 같은 메타데이터, 감시.
**실패:** OS를 건드리는 함수는 모두 `| Fail`. 이유 문구는 `no such file 'a.txt'`처럼 경로를 포함한다.

| 이름 | 시그니처 | 비용 | 상태 |
|---|---|---|---|
| `ReadFile` | `str \| Fail ReadFile(str path)` | 할당, O(크기) | 있음 |
| `WriteFile` | `void \| Fail WriteFile(str path, str data)` 덮어씀 | O(크기) | 있음 |
| `AppendFile` | `void \| Fail AppendFile(str path, str data)` 없으면 만듦 | O(크기) | [제안] |
| `Remove` | `void \| Fail Remove(str path)` 파일이나 빈 디렉터리 | | [제안] |
| `Rename` | `void \| Fail Rename(str from, str to)` | | [제안] |
| `MakeDir` | `void \| Fail MakeDir(str path)` 한 단계만. 이미 있으면 실패 | | [제안] |
| `ListDir` | `str[] \| Fail ListDir(str path)` 이름만, `.`·`..` 뺌, 바이트 순 정렬(운영체제마다 순서가 달라서) | 할당 | [제안] |

`ReadLines`는 두지 않는다. `text::Lines(try fs::ReadFile(p))`와 같은 일을 하는 두 번째 이름이기 때문이다.

## 6. std::text — 문자열 계산

**맡는 일:** `str`을 읽어 새 값(`str`, `str[]`, `int`, `bool`)을 만드는 순수 계산. OS를 건드리지 않으므로 `| Fail`이 없다.
**맡지 않는 일:** 문자열 → 숫자(→ 내장 `try ToType`), 정규식(0.2 이후 검토), 유니코드 대소문자·정규화·로케일, 서식 문자열, 문자열 수정(→ `s.Append`).

| 묶음 | 이름 | 시그니처와 규칙 | 비용 | 상태 |
|---|---|---|---|---|
| 찾기 | `Contains` | `bool Contains(str s, str part)` | O(n·m) | 있음 |
| | `Find` | `int Find(str s, str part)` 없으면 실행 중 오류 | O(n·m) | 있음 |
| | `FindFrom` | `int FindFrom(str s, str part, int from)` `from`부터. 없으면 실행 중 오류 | O(n·m) | [제안] |
| | `FindLast` | `int FindLast(str s, str part)` | O(n·m) | [제안] |
| | `Count` | `int Count(str s, str part)` 겹치지 않게 셈. `part`가 `""`이면 실행 중 오류 | O(n·m) | [제안] |
| | `StartsWith`, `EndsWith` | `bool StartsWith(str s, str prefix)` | O(m) | [제안] |
| 나누기·잇기 | `Split`, `Join` | | 할당 | 있음 |
| | `Fields` | `str[] Fields(str s)` 공백(스페이스, 탭, 줄바꿈)이 이어진 곳에서 나눔. 빈 칸 없음 | 할당 | [제안] |
| | `Lines` | `str[] Lines(str s)` `\n`으로 나누고 끝의 `\r`을 뗌. 마지막 빈 줄은 만들지 않음 | 할당 | [제안] |
| | `Slice` | | 할당 | 있음 |
| 다듬기 | `Trim` | | 할당 | 있음 |
| | `Replace` | | 할당 | 있음 |
| | `Repeat` | `str Repeat(str s, int n)` `n < 0`이면 실행 중 오류 | 할당 O(n·len) | [제안] |
| | `ToUpper`, `ToLower` | ASCII 글자만 바꿈 | 할당 | [제안] |
| | `PadLeft`, `PadRight` | `str PadLeft(str s, int width)` 스페이스로 `width` 글자(UTF-8 글자 수)까지 채움. 이미 길면 그대로 | 할당 | [제안] |
| 글자 | `CharLen` | `int CharLen(str s)` UTF-8 글자 수 | O(n) | [제안] |
| 숫자 서식 | `FormatFloat` | `str FormatFloat(float x, int digits)` 소수점 아래 `digits`자리, 반올림. `digits`는 0..17, 밖이면 실행 중 오류 | 할당 | [제안] |

찾기 반복은 특별한 값 없이 이렇게 쓴다: `int n = text::Count(s, ",")` 후 `n`번 `FindFrom`.

## 7. 이번 범위 밖 (참고)

| 모듈 | 지금 | 메모 |
|---|---|---|
| `std::os` | `Args`, `Exit` | 환경 변수 `Env`는 필요가 생기면 |
| `std::math` | `Sqrt`, `Pow` | `Floor`, `Ceil`, `Round`가 빠져 있다. `ToType(x, int)`는 0 쪽으로 버리기만 한다 |
| `std::rand`, `std::time` | 없음 | 난수와 시간은 다른 언어라면 기본이다. 0.0.5에 넣을지 결정 필요 (S6) |

## 8. 주인이 결정할 항목

| # | 질문 | Claude 추천 | 이유 |
|---|---|---|---|
| S1 | 모듈마다 맡는 일·맡지 않는 일(3~6절의 굵은 글씨)이 맞는가 | 이대로 | 이 경계가 정해져야 함수 심사가 가능하다 |
| S2 | 바이트로 str 만들기: `s.AppendByte(b)`(내장 메서드) 또는 `text::FromByte(b)`(새 str) | `AppendByte` | 글자 하나마다 새 str을 할당하지 않는다. 맵을 그릴 때 한 줄 버퍼에 붙여 나간다 |
| S3 | 배열 `Contains`/`IndexOf`를 내장으로 둘 것인가 | 둔다 (`==` 되는 타입만) | `Sort`와 같은 근거. 없으면 누구나 같은 반복문을 쓴다 |
| S4 | 경로 조작(`Join`, `Base`, `Ext`, `Dir`)을 어디에 둘 것인가 | 0.0.5에서는 빼고, 나중에 `std::path`로 | `fs`는 OS를 건드리는 함수만 두고, 문자열 계산은 섞지 않는다 (Go의 `path/filepath`와 같은 분리) |
| S5 | 바이너리 파일(`u8[] \| Fail ReadBytes`, `WriteBytes`) | 0.0.5에서는 빼기 | 지금 프로그램은 텍스트만 다룬다. 넣는 비용은 작으니 필요하면 바로 |
| S6 | `std::rand`, `std::time`을 0.0.5에 넣을 것인가 | 넣는다 (`rand`: 시드, `Int(lo, hi)`, `Float()` / `time`: `NowMs`, `Sleep`) | 다른 언어 대비 가장 큰 빈자리. 다만 이번 요청 범위 밖이라 따로 결정 |
| S7 | `PadLeft`의 폭을 글자 수로 셀 것인가 | 글자 수 | 바이트 수면 한글이 어긋난다. 한글 글자 하나가 터미널 두 칸인 문제는 다루지 않는다 (문서에 적음) |

## 9. 승인되면

1. 결정한 항목을 GRAMMAR 14절(표준 라이브러리)과 내장 목록에 반영한다.
2. 함수 묶음마다(내장 배열, io, fs, text) 구현하고, 함수마다 golden 테스트, 실패와 실행 중 오류 테스트를 세 프리셋에서 돌린다.
3. 버전 올리기는 주인이 한다.

# 표준 라이브러리 참조

표준 라이브러리는 `use`로 가져옵니다. 가져오지 않은 라이브러리는 쓸 수 없고, 호출은 언제나 `모듈.함수(...)` 형태입니다.

```bibian
use std.io                  // std.io 전체
use std.fs { ReadFile }     // std.fs 중 ReadFile만 허용

void | Fail Main() {
    str text <- try fs.ReadFile("input.txt")
    io.PrintLn(text.ByteLen())
}
```

- `{ 목록 }`은 가져오기가 아니라 허용 목록입니다. 목록에 있어도 호출은 `fs.ReadFile`입니다.
- 빈 `{}`는 오류입니다 ([P0021](errors.md#p0021)). 전체를 쓰려면 괄호를 빼세요.
- 비용은 서명에 드러납니다. 소유 타입(`str`, `T[]`)을 돌려주면 할당이 있고, 그 결과는 `<-`로 받습니다.

> **구현 상태 (2026-12-05):** 가져오기와 호출 검사는 구현되어 있습니다. 실제 입출력은 실행 파일 생성이 구현된 뒤 동작합니다.

## 라이브러리별 포함 항목

| 라이브러리 | 함수 | 서명 | 실패 | 할당 |
|---|---|---|---|---|
| `std.io` | `Print` | `void Print(...)` | 없음 | 없음 |
| `std.io` | `PrintLn` | `void PrintLn(...)` | 없음 | 없음 |
| `std.fs` | `ReadFile` | `str \| Fail ReadFile(str path)` | 있음 | 파일 크기만큼 |

## std.io

### `io.Print(...)`, `io.PrintLn(...)`

- 인자 개수가 자유로운 유일한 함수입니다 (언어의 유일한 특례).
- 인자는 `int`, `u8`, `float`, `bool`, `str`만 받습니다. 배열이나 구조체는 [T0005](errors.md#t0005)입니다. 부분을 나눠 출력하세요.
- 인자는 빌립니다. 복사하지 않습니다.
- `PrintLn`은 끝에 줄바꿈을 붙입니다.
- `float`는 기본 소수점 아래 6자리(C의 `%f`)로 출력하고 끝의 0은 정리합니다. 자릿수를 바꾸는 옵션이 생길 예정입니다 (형태 미정).
- 인자 사이에는 아무것도 넣지 않습니다. 띄어 쓰려면 `" "`를 인자로 넣으세요. `u8`은 숫자로 출력합니다.

```bibian
use std.io

void Main() {
    io.Print("a = ", 1)
    io.PrintLn(", ok: ", true)
}
```

## std.fs

### `fs.ReadFile(path)`

`str | Fail ReadFile(str path)`. 파일 전체를 읽어 새 `str`로 돌려줍니다.

- 소유 값을 돌려주므로 `<-`로 받습니다. 결과를 버리면 오류입니다 ([T0029](errors.md#t0029)).
- 실패할 수 있으므로 `try`가 필요합니다 ([T0010](errors.md#t0010)).
- `path`는 빌립니다.

```bibian
use std.fs { ReadFile }

void Main() {
    str text <- try fs.ReadFile("input.txt") or ""
}
```

## 다음 후보 (아직 없음)

`io.ReadLine`, `fs.WriteFile`, `std.os` (`Args`, `Exit`). `std.text`, `std.math`는 예제에서 필요가 생길 때 추가합니다. 추가할 때마다 [기능 입장 심사](../superpowers/specs/2026-12-05-bibian-v0.1-design.md)를 거칩니다.

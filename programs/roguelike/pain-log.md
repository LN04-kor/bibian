# 우회 기록 (pain log)

0.0.4 문법만으로 로그라이크를 쓰면서 "이렇게 쓰고 싶었는데 못 해서 돌아갔다"는 곳을 적는다.
명세: docs/superpowers/specs/2026-12-08-roguelike-validation-design.md

분류: (가) 0.1.0에서 고침, (나) 0.2로 (제네릭·맵 등), (다) 의도된 비용이라 둠. 분류는 다 쓴 뒤에 정해도 된다.

## Lantern Below (오너 작성, bbnc 0.0.8-alpha.2, 8파일 1,922줄, 2026-12-12)

분류 확정 (2026-12-12 오너 "그대로"). 처리 커밋은 dev 기준. 결정 기록: docs/pending-decisions.md D절.

| # | 파일:줄 | 하고 싶었던 것 | 실제로 쓴 코드 (요약) | 추가 줄 수 | 분류 |
|---|---|---|---|---|---|
| 1 | trials.bbn:238, 250 | 선언과 동시에 `X x <- try F() or { return ... }` | 자리용 값으로 먼저 초기화 후 대입. `run::Expedition state <- run::Begin(42)`는 자리용인데 맵 생성 전체가 실제로 실행됨 (숨은 비용) | 2곳 × 1줄 + 불필요한 실행 | (가) **처리됨 49827bd** (let-else, T0037) |
| 2 | rules.bbn:114, journal.bbn:25·40 | 키 ↔ Action 표를 한 곳에 | 같은 표를 3벌: str→Action if 9개, u8→Action if 9개, Action→u8 match | 약 60줄 | (가) **처리됨 2c5479f** (정수·u8 match). str은 (나) |
| 3 | rules.bbn:82·98 | 방향 0~3을 분기 | int 방향 + if 사슬 2개 (`Offset`, `Move`), 범위 밖은 -1 | 약 15줄 | (가) **처리됨 2c5479f** (int match) |
| 4 | 전체 (291줄) | 자주 쓰는 타입·상수를 짧게 | `rules::Tile.Rock`, `rules::Item.None` 등 `rules::` 접두가 291줄(15%)에 등장. `use "rules.bbn" { Tile }`는 허용 목록일 뿐 접두는 그대로 | 0 (가독성) | (가) **처리됨 9e0302c** (`use ... as r`) |
| 5 | view.bbn:114, 136-150 | 숫자를 문자열 버퍼에 바로 붙이기 | `Stat()` 도우미: `ToType(n, str)` + 라벨 깊은 복사 + Append. Frame 한 장에 17회, 회당 할당 2~3번 (`bbnc copies`의 view.bbn:116) | 도우미 6줄 + 할당 | (가) **처리됨 e343d87** (`s.Append(n)`, 렌더 23% 빨라짐) |
| 6 | actors.bbn:269-280, run.bbn:156 | 자유 함수에서 배열 원소 수정 | 자유 함수는 읽기만 하고 새 위치를 반환, 상태 변경은 `Expedition` mut 메서드에 집중 → run.bbn이 가장 큼(376줄) | 구조 비용 | (가) **처리됨 527d122** (`mut` 매개변수) |
| 7 | actors.bbn:231, rules.bbn:95·151 | "없음"을 타입으로 | -1 센티널 12곳. 표준 라이브러리는 센티널 금지로 정했지만 사용자 코드는 다른 수단이 없음 | 0 | (나) **결정**: 0.2 제네릭과 함께 `Optional<T>` |
| 8 | run.bbn:273-307 | 구조체 전 필드를 체크섬에 | `Mix(...)` 수동 20여 줄 | 약 20줄 | (다) 리플렉션 없음은 의도. 기록만 |
| 9 | trials.bbn:61, run.bbn:329, map.bbn:230 | 0/빈 값 위주 구조체 생성 | 11~15개 필드를 모두 나열 (T0012) | 회당 2~3줄 | (다) 명시성 원칙상 유지 권장. 다만 같은 생성 함수(`Start`, `Novice`)로 감싸는 관례 문서화 |
| 10 | actors.bbn, pack 최소 재현 | 같은 파일에서 `Pack.Valid()`와 자유 함수 `Valid()` | 자유 함수 이름을 `FormationValid`로 바꿈. R0001 메시지가 "이미 선언됨"이라 원인(메서드는 self 없이 호출 가능해 이름 공간 공유)을 알려주지 않음 | 0 | (가) **처리됨 b33b51c** (메시지만, 규칙 유지) |
| 11 | run.bbn:156-200 등 | 배열 원소 반복 | `loop range(... until foes.Len())` 13곳, `foes[i].` 30회 반복 | 0 (가독성) | (다) **결정**: 넣지 않음 (Q6 유지) |
| 12 | trials.bbn:77·82 | 배열에 복사본 넣기 | `X first = state` 후 `Push(<-first)` 2줄 (O0007) | 회당 1줄 | (다) 복사 비용 표시 목적. 유지 |

추가 (빌드): `bbnc run`은 -O1, `build`는 -O2 (33944e9). Lantern 기준 run 빌드 1.12s→0.74s.

/* std::rand: 의사 난수 (암호용 아님). 생성 C에서 코어 런타임(runtime/bbn_rt.c) 뒤에 붙는다. 다른 std 파일을 부르지 않는다.
 * "//bbn " 줄은 bibian 시그니처다 (src/std/std.h).
 * 숨은 전역 상태가 없다: 생성기 상태는 부른 쪽의 u64 변수이고, 바뀌는 호출은 'mut'으로 넘긴다.
 * 생성기는 wyrand (64비트 상태 하나, 주기 2^64). 같은 시드는 OS·컴파일러와 무관하게 같은 수열을 만든다. */

BBN_FN uint64_t bbn_rand_next(uint64_t *s) {
    *s += 0xa0761d6478bd642fULL;
    __uint128_t m = (__uint128_t)*s * (*s ^ 0xe7037ed1a0b428dbULL);
    return (uint64_t)(m >> 64) ^ (uint64_t)m;
}

//bbn u64 Seed(int seed)
/* 시드로 생성기 상태를 만든다. 실행마다 다르게 하려면 rand::Seed(time::NowMs()) */
BBN_FN uint64_t bbn_std_rand_Seed(const char *bbn_where, int64_t seed) {
    (void)bbn_where;
    uint64_t x = (uint64_t)seed + 0x9e3779b97f4a7c15ULL; /* splitmix64 한 번: 가까운 시드도 멀리 떨어뜨린다 */
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return x ^ (x >> 31);
}

//bbn int Int(mut u64 state, int lo, int hi)
/* lo 이상 hi 미만의 정수 (loop range의 until과 같은 반열림). 치우침 없음. hi <= lo는 실행 중 오류 */
BBN_FN int64_t bbn_std_rand_Int(const char *bbn_where, uint64_t *state, int64_t lo, int64_t hi) {
    if (hi <= lo) bbn_panic(bbn_where, "'Int' needs lo < hi, got %lld and %lld", (long long)lo, (long long)hi);
    uint64_t span = (uint64_t)hi - (uint64_t)lo;
    uint64_t limit = (0 - span) % span; /* 2^64 mod span: 이 아래의 값은 버려 치우침을 없앤다 */
    uint64_t x;
    do x = bbn_rand_next(state);
    while (x < limit);
    return (int64_t)((uint64_t)lo + x % span);
}

//bbn float Float(mut u64 state)
/* 0.0 이상 1.0 미만 (53비트 정밀도) */
BBN_FN double bbn_std_rand_Float(const char *bbn_where, uint64_t *state) {
    (void)bbn_where;
    return (double)(bbn_rand_next(state) >> 11) * 0x1.0p-53;
}

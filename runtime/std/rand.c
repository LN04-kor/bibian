/* std::rand: 의사 난수 (암호용 아님). 생성 C에서 코어 런타임(runtime/bbn_rt.c) 뒤에 붙는다. 다른 std 파일을 부르지 않는다.
 * "//bbn " 줄은 bibian 시그니처다 (src/std/std.h).
 * 프로그램에 하나뿐인 생성기(xoshiro256**)를 쓴다. Seed를 부르지 않으면 시드 0으로 시작하므로
 * 실행할 때마다 같은 수가 나온다 (재현 가능). 매번 다르게 하려면 rand::Seed(time::NowMs()). */

static __attribute__((unused)) uint64_t bbn_rand_s[4] = {0xe220a8397b1dcdafULL, 0x6e789e6aa1b965f4ULL, 0x06c45d188009454fULL, 0xf88bb8a8724c81ecULL}; /* = Seed(0) */

BBN_FN uint64_t bbn_rand_rotl(uint64_t x, int k) { return (x << k) | (x >> (64 - k)); }

BBN_FN uint64_t bbn_rand_next(void) {
    uint64_t *s = bbn_rand_s;
    uint64_t r = bbn_rand_rotl(s[1] * 5, 7) * 9, t = s[1] << 17;
    s[2] ^= s[0];
    s[3] ^= s[1];
    s[1] ^= s[2];
    s[0] ^= s[3];
    s[2] ^= t;
    s[3] = bbn_rand_rotl(s[3], 45);
    return r;
}

//bbn void Seed(int seed)
/* 같은 시드는 언제나 같은 수열을 만든다 (OS·컴파일러와 무관) */
BBN_FN void bbn_std_rand_Seed(const char *bbn_where, int64_t seed) {
    (void)bbn_where;
    uint64_t z = (uint64_t)seed;
    for (int i = 0; i < 4; i++) { /* splitmix64로 상태를 채운다 */
        z += 0x9e3779b97f4a7c15ULL;
        uint64_t x = z;
        x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
        x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
        bbn_rand_s[i] = x ^ (x >> 31);
    }
}

//bbn int Int(int lo, int hi)
/* lo 이상 hi 미만의 정수 (loop range의 until과 같은 반열림). 치우침 없음. hi <= lo는 실행 중 오류 */
BBN_FN int64_t bbn_std_rand_Int(const char *bbn_where, int64_t lo, int64_t hi) {
    if (hi <= lo) bbn_panic(bbn_where, "'Int' needs lo < hi, got %lld and %lld", (long long)lo, (long long)hi);
    uint64_t span = (uint64_t)hi - (uint64_t)lo;
    uint64_t limit = (0 - span) % span; /* 2^64 mod span: 이 아래의 값은 버려 치우침을 없앤다 */
    uint64_t x;
    do x = bbn_rand_next();
    while (x < limit);
    return (int64_t)((uint64_t)lo + x % span);
}

//bbn float Float()
/* 0.0 이상 1.0 미만 (53비트 정밀도) */
BBN_FN double bbn_std_rand_Float(const char *bbn_where) {
    (void)bbn_where;
    return (double)(bbn_rand_next() >> 11) * 0x1.0p-53;
}

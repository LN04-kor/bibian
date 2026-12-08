/* std::math: 실수 계산. 생성 C에서 코어 런타임(runtime/bbn_rt.c) 뒤에 붙는다. 다른 std 파일을 부르지 않는다.
 * "//bbn " 줄은 bibian 시그니처다 (src/std/std.h). Min, Max, Abs는 모든 숫자 타입에 동작하므로 내장이다. */

//bbn float Sqrt(float x)
/* 음수면 실행 중 오류 (부르는 쪽이 막을 수 있는 잘못) */
BBN_FN double bbn_std_math_Sqrt(const char *bbn_where, double x) {
    if (x < 0) bbn_panic(bbn_where, "Sqrt of a negative number (%g)", x);
    return __builtin_sqrt(x);
}

//bbn float Pow(float x, float y)
/* 결과가 실수가 아니면 (음수의 분수 제곱 등) 실행 중 오류 */
BBN_FN double bbn_std_math_Pow(const char *bbn_where, double x, double y) {
    double r = __builtin_pow(x, y);
    if (r != r && x == x && y == y) bbn_panic(bbn_where, "Pow(%g, %g) is not a real number", x, y);
    return r;
}

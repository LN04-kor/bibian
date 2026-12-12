#include <cstdint>
#include <cstdio>
int main() {
    int64_t acc = 1;
    for (int64_t i = 0; i < 200000000; i++) acc = (acc * 31 + i) % 1000000007;
    std::printf("%lld\n", (long long)acc);
}

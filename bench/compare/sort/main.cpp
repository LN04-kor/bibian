#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <vector>
static uint64_t next(uint64_t &s) {
    s ^= s << 13;
    s ^= s >> 7;
    s ^= s << 17;
    return s;
}
int main() {
    uint64_t seed = 88172645463325252ULL;
    const size_t n = 5000000;
    std::vector<int64_t> xs;
    for (size_t i = 0; i < n; i++) xs.push_back((int64_t)(next(seed) % 1000000000ULL));
    std::sort(xs.begin(), xs.end());
    int64_t check = 0;
    for (size_t i = 0; i < n; i += 1000) check = (check + xs[i]) % 1000000007;
    std::printf("%lld %lld %lld\n", (long long)xs[0], (long long)xs[n - 1], (long long)check);
}

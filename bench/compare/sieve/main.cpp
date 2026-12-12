#include <cstdio>
#include <vector>
int main() {
    long n = 50000000;
    std::vector<bool> composite(n + 1, false);
    long count = 0;
    for (long i = 2; i <= n; i++) {
        if (!composite[i]) {
            count++;
            for (long j = i * i; j <= n; j += i) composite[j] = true;
        }
    }
    std::printf("%ld\n", count);
}

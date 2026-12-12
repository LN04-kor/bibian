#include <cstdint>
#include <cstdio>
int main() {
    const int64_t size = 1600, maxIter = 200;
    int64_t inside = 0, total = 0;
    for (int64_t py = 0; py < size; py++) {
        double ci = (double)py * 3.0 / (double)size - 1.5;
        for (int64_t px = 0; px < size; px++) {
            double cr = (double)px * 3.0 / (double)size - 2.0;
            double zr = 0.0, zi = 0.0;
            int64_t k = 0;
            while (k < maxIter && zr * zr + zi * zi <= 4.0) {
                double t = zr * zr - zi * zi + cr;
                zi = 2.0 * zr * zi + ci;
                zr = t;
                k++;
            }
            total += k;
            if (k == maxIter) inside++;
        }
    }
    std::printf("%lld %lld\n", (long long)inside, (long long)total);
}

#include <cstdint>
#include <cstdio>
#include <vector>
struct Particle {
    int64_t x, y, vx, vy;
    void step(int64_t size) {
        x += vx; y += vy;
        if (x < 0 || x >= size) { vx = -vx; x += vx + vx; }
        if (y < 0 || y >= size) { vy = -vy; y += vy + vy; }
    }
};
int main() {
    const int64_t n = 1000000, size = 10000;
    std::vector<Particle> ps;
    for (int64_t i = 0; i < n; i++) ps.push_back({(i * 7919) % size, (i * 104729) % size, i % 7 - 3, i % 5 - 2});
    for (int t = 0; t < 200; t++) for (size_t i = 0; i < ps.size(); i++) ps[i].step(size);
    int64_t sum = 0;
    for (auto &p : ps) sum += p.x * 3 + p.y;
    std::printf("%lld\n", (long long)sum);
}

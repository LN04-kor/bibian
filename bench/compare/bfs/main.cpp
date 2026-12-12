#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <vector>
static uint64_t next(uint64_t &s) { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return s; }
static void visit(std::vector<int64_t> &dist, std::vector<long> &queue, const std::vector<bool> &wall, long to, int64_t d) {
    if (!wall[to] && dist[to] < 0) { dist[to] = d; queue.push_back(to); }
}
int main() {
    const long w = 3000, h = 3000;
    uint64_t seed = 88172645463325252ULL;
    std::vector<bool> wall;
    for (long i = 0; i < w * h; i++) wall.push_back(next(seed) % 100 < 30);
    wall[0] = false;
    std::vector<int64_t> dist(w * h, -1);
    std::vector<long> queue{0};
    dist[0] = 0;
    size_t head = 0;
    while (head < queue.size()) {
        long c = queue[head++];
        long x = c % w, y = c / w;
        int64_t d = dist[c] + 1;
        if (x > 0) visit(dist, queue, wall, c - 1, d);
        if (x < w - 1) visit(dist, queue, wall, c + 1, d);
        if (y > 0) visit(dist, queue, wall, c - w, d);
        if (y < h - 1) visit(dist, queue, wall, c + w, d);
    }
    int64_t sum = 0, far = 0;
    for (int64_t v : dist) if (v > 0) { sum += v; far = std::max(far, v); }
    std::printf("%zu %lld %lld\n", queue.size(), (long long)far, (long long)sum);
}

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
int main() {
    std::ifstream f("input.txt", std::ios::binary);
    if (!f) { std::fprintf(stderr, "cannot read input.txt\n"); return 1; }
    std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    int64_t lines = 0, words = 0, longest = 0, cur = 0;
    for (unsigned char c : text) {
        if (c == ' ' || c == '\n' || c == '\t' || c == '\r') {
            if (c == '\n') lines++;
            if (cur > 0) { words++; longest = std::max(longest, cur); cur = 0; }
        } else {
            cur++;
        }
    }
    if (cur > 0) { words++; longest = std::max(longest, cur); }
    std::printf("%lld %lld %lld\n", (long long)lines, (long long)words, (long long)longest);
}

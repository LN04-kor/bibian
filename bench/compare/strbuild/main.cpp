#include <charconv>
#include <cstdio>
#include <string>
int main() {
    std::string s;
    char buf[24];
    for (long long i = 0; i < 20000000; i++) {
        auto r = std::to_chars(buf, buf + sizeof buf, i);
        s.append(buf, r.ptr);
        s.push_back(',');
    }
    long long sum = 0;
    for (unsigned char c : s) sum += c;
    std::printf("%zu %lld\n", s.size(), sum);
}

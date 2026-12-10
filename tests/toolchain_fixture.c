#include <stdio.h>
#include <string.h>

int main(int argc, char **argv) {
    if (argc == 2 && strcmp(argv[1], "version") == 0) {
        puts("bbnc 0.0.10");
        return 0;
    }
    if (argc == 3 && strcmp(argv[1], "probe") == 0) {
        puts(argv[2]);
        return 42;
    }
    return 2;
}

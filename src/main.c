/* bbnc 명령줄. 실제 일은 driver(라이브러리)가 한다. */
#include "driver/driver.h"

int main(int argc, char **argv) {
    return driver_run(argc, argv);
}

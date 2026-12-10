#ifndef BBN_TOOLCHAIN_H
#define BBN_TOOLCHAIN_H

extern const char TOOLCHAIN_USAGE[];
extern const char TOOLCHAIN_HELP[];

/* Returns -1 when the regular driver should handle the command. */
int toolchain_dispatch(int argc, char **argv);
int toolchain_run(int argc, char **argv);

#endif

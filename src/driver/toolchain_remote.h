#ifndef BBN_TOOLCHAIN_REMOTE_H
#define BBN_TOOLCHAIN_REMOTE_H

#include <stdbool.h>

#include "base/base.h"

bool toolchain_version_valid(const char *version);
int toolchain_version_compare(const char *a, const char *b);
/* Writes one compatible release tag per line, newest first. */
int toolchain_available(Buf *out, bool include_prereleases);
int toolchain_install(const char *prefix, const char *version);

#endif

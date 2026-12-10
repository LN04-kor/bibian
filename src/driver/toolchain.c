/* Versioned installations created by the release installers. */
#include "driver/toolchain.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "base/base.h"
#include "driver/proc.h"
#include "driver/sys.h"

const char TOOLCHAIN_USAGE[] = "bbnc toolchain list | bbnc toolchain run <version> <command> [args...]";
const char TOOLCHAIN_HELP[] =
    "List or run versions installed by install.sh --managed or install.ps1 -Managed.\n"
    "Use BIBIAN_PREFIX to select the same install prefix as the installer.\n";

static bool valid_version(const char *s) {
    if (*s < '0' || *s > '9') return false;
    for (; *s; s++) {
        if ((*s < '0' || *s > '9') && (*s < 'A' || *s > 'Z') &&
            (*s < 'a' || *s > 'z') && *s != '.' && *s != '-')
            return false;
        if (*s == '.' && !s[1]) return false; /* Win32 trims trailing dots in paths. */
    }
    return true;
}

static void executable(Buf *path, const char *root, const char *version) {
    char sep = sys_sep();
    buf_printf(path, "%s%c%s%cbin%cbbnc%s", root, sep, version, sep, sep, proc_exe_suffix());
}

typedef struct { char **items; size_t len, cap; } Versions;

typedef struct {
    const char *root;
    Versions versions;
} List;

static void add_version(const char *name, void *context) {
    List *list = context;
    if (!valid_version(name)) return;
    Buf path = {0};
    executable(&path, list->root, name);
    if (sys_is_file(path.data)) {
        size_t size = strlen(name) + 1;
        char *version = bbn_malloc(size);
        memcpy(version, name, size);
        vec_push(&list->versions, version);
    }
    buf_free(&path);
}

static int compare_versions(const void *a, const void *b) {
    return strcmp(*(char *const *)a, *(char *const *)b);
}

static int list_versions(const char *root) {
    List list = {root, {0}};
    int rc = sys_each_entry(root, add_version, &list);
    if (rc != 0) fprintf(stderr, "error: cannot list '%s'\n", root);
    if (rc == 0 && list.versions.len > 1)
        qsort(list.versions.items, list.versions.len, sizeof *list.versions.items, compare_versions);
    for (size_t i = 0; i < list.versions.len; i++) {
        if (rc == 0) puts(list.versions.items[i]);
        free(list.versions.items[i]);
    }
    vec_free(&list.versions);
    return rc != 0;
}

int toolchain_run(int argc, char **argv) {
    bool list = argc == 1 && strcmp(argv[0], "list") == 0;
    bool run = argc >= 3 && strcmp(argv[0], "run") == 0 && valid_version(argv[1]);
    if (!list && !run) {
        fprintf(stderr, "usage: %s\n", TOOLCHAIN_USAGE);
        return 2;
    }

    const char *prefix = getenv("BIBIAN_PREFIX");
    char *default_prefix = NULL;
    if (!prefix || !*prefix) prefix = default_prefix = sys_default_prefix();
    char *absolute = prefix ? sys_absolute(prefix) : NULL;
    free(default_prefix);
    if (!absolute) {
        fputs("error: cannot resolve installation prefix; set BIBIAN_PREFIX\n", stderr);
        return 1;
    }
    Buf root = {0};
    buf_printf(&root, "%s%cversions", absolute, sys_sep());
    free(absolute);

    int rc;
    if (list) {
        rc = list_versions(root.data);
    } else {
        Buf path = {0};
        executable(&path, root.data, argv[1]);
        if (!sys_is_file(path.data)) {
            fprintf(stderr, "error: Bibian version '%s' is not installed\n", argv[1]);
            rc = 1;
        } else {
            /* The version slot becomes argv[0]; the child's arguments stay intact. */
            argv[1] = path.data;
            rc = proc_run(argv + 1);
            if (rc < 0) {
                fprintf(stderr, "error: cannot run '%s'\n", path.data);
                rc = 1;
            }
        }
        buf_free(&path);
    }
    buf_free(&root);
    return rc;
}

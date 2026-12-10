/* Versioned installations created by the release installers. */
#include "driver/toolchain.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "base/base.h"
#include "driver/proc.h"
#include "driver/sys.h"
#include "driver/toolchain_remote.h"

const char TOOLCHAIN_USAGE[] = "bbnc toolchain <list|available|check|install|update|default|run> [args...]";
const char TOOLCHAIN_HELP[] =
    "  list                            list installed versions\n"
    "  available                       list downloadable versions for this platform\n"
    "  check                           compare the default with the newest release\n"
    "  install [version]               install a release; defaults to the newest\n"
    "  update                          install and select a newer release\n"
    "  default [version]               show or set the default installed version\n"
    "  run <version|default> <command> [args...]\n"
    "Use BIBIAN_PREFIX to choose the installation prefix.\n";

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
    if (!toolchain_version_valid(name)) return;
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
    return toolchain_version_compare(*(char *const *)a, *(char *const *)b);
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

static int set_default(const char *root, const char *version) {
    Buf path = {0};
    executable(&path, root, version);
    bool installed = sys_is_file(path.data);
    buf_free(&path);
    if (!installed) {
        fprintf(stderr, "error: Bibian version '%s' is not installed\n", version);
        return 1;
    }
    buf_printf(&path, "%s%cdefault", root, sys_sep());
    int rc = sys_write_file(path.data, version, strlen(version));
    if (rc != 0) fprintf(stderr, "error: cannot save '%s'\n", path.data);
    else if (strcmp(version, BBN_VERSION) != 0)
        fprintf(stderr,
                "note: 'bbnc' on PATH is still %s; use 'bbnc toolchain run default <command>' to run %s\n",
                BBN_VERSION, version);
    buf_free(&path);
    return rc != 0;
}

/* A hand-edited file usually ends with a newline. */
static void trim_end(char *s) {
    size_t n = strlen(s);
    while (n && strchr(" \t\r\n", s[n - 1])) s[--n] = 0;
}

static int read_default(const char *root, char **version) {
    Buf path = {0};
    buf_printf(&path, "%s%cdefault", root, sys_sep());
    size_t len;
    int rc = 0;
    *version = NULL;
    if (sys_exists(path.data) &&
        (os_read_file(path.data, version, &len) != 0 || strlen(*version) != len ||
         (trim_end(*version), !toolchain_version_valid(*version)))) {
        fprintf(stderr, "error: cannot read a valid version from '%s'\n", path.data);
        free(*version);
        *version = NULL;
        rc = 1;
    }
    buf_free(&path);
    return rc;
}

static int run_version(const char *root, const char *version, char **child) {
    Buf path = {0};
    char *current = NULL;
    if (version) {
        executable(&path, root, version);
        if (!sys_is_file(path.data)) {
            fprintf(stderr, "error: Bibian version '%s' is not installed\n", version);
            buf_free(&path);
            return 1;
        }
    } else {
        current = sys_self_path();
        if (!current) {
            fputs("error: cannot locate the current bbnc executable\n", stderr);
            return 1;
        }
    }
    child[0] = current ? current : path.data;
    int rc = proc_run(child);
    if (rc < 0) {
        fprintf(stderr, "error: cannot run '%s'\n", child[0]);
        rc = 1;
    }
    free(current);
    buf_free(&path);
    return rc;
}

static int remote_command(const char *command, const char *root, const char *prefix, const char *baseline) {
    Buf versions = {0};
    int rc = toolchain_available(&versions);
    if (rc == 0 && strcmp(command, "available") == 0) {
        if (versions.len) fputs(versions.data, stdout);
    } else if (rc == 0 && !versions.len) {
        fputs("error: no downloadable Bibian releases for this platform\n", stderr);
        rc = 1;
    } else if (rc == 0) {
        versions.data[strcspn(versions.data, "\n")] = 0;
        const char *latest = versions.data;
        bool newer = toolchain_version_compare(latest, baseline) > 0;
        if (strcmp(command, "install") == 0) {
            rc = toolchain_install(prefix, latest);
        } else {
            printf("current: %s\nlatest: %s\n%s\n", baseline, latest,
                   newer ? "update available" : "no newer release");
            fflush(stdout);
            if (newer && strcmp(command, "update") == 0) {
                rc = toolchain_install(prefix, latest);
                if (rc == 0) rc = set_default(root, latest);
            }
        }
    }
    buf_free(&versions);
    return rc;
}

int toolchain_run(int argc, char **argv) {
    const char *command = argc ? argv[0] : "";
    const char *version = argc >= 2 ? argv[1] : NULL;
    bool tagged = version && toolchain_version_valid(version);
    bool list = argc == 1 && strcmp(command, "list") == 0;
    bool run = argc >= 3 && strcmp(command, "run") == 0 && (tagged || strcmp(version, "default") == 0);
    bool select = strcmp(command, "default") == 0 && (argc == 1 || (argc == 2 && tagged));
    bool install = strcmp(command, "install") == 0 && (argc == 1 || (argc == 2 && tagged));
    bool check = argc == 1 && (strcmp(command, "check") == 0 || strcmp(command, "update") == 0);
    bool available = argc == 1 && strcmp(command, "available") == 0;
    if (!list && !run && !select && !install && !check && !available) {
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

    int rc = 0;
    char *selected = NULL;
    bool needs_default = check || (select && !version) || (run && !tagged);
    if (needs_default) rc = read_default(root.data, &selected);
    if (rc == 0) {
        if (list) rc = list_versions(root.data);
        else if (run) rc = run_version(root.data, tagged ? version : selected, argv + 1);
        else if (select && version) rc = set_default(root.data, version);
        else if (select) printf("%s\n", selected ? selected : BBN_VERSION);
        else if (install && version) rc = toolchain_install(absolute, version);
        else rc = remote_command(command, root.data, absolute, selected ? selected : BBN_VERSION);
    }
    free(selected);
    buf_free(&root);
    free(absolute);
    return rc;
}

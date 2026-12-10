#include "driver/toolchain_remote.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "driver/proc.h"
#include "driver/sys.h"
#include "bbn_installer_embed.h"

bool toolchain_version_valid(const char *s) {
    if (*s < '0' || *s > '9') return false;
    for (; *s; s++) {
        if ((*s < '0' || *s > '9') && (*s < 'A' || *s > 'Z') &&
            (*s < 'a' || *s > 'z') && *s != '.' && *s != '-')
            return false;
        if (*s == '.' && !s[1]) return false;
    }
    return true;
}

static int compare_part(const char *a, size_t an, const char *b, size_t bn) {
    bool a_numeric = an && strspn(a, "0123456789") >= an;
    bool b_numeric = bn && strspn(b, "0123456789") >= bn;
    if (a_numeric && b_numeric) {
        while (an > 1 && *a == '0') a++, an--;
        while (bn > 1 && *b == '0') b++, bn--;
        if (an != bn) return an < bn ? -1 : 1;
    } else if (a_numeric != b_numeric) {
        return a_numeric ? -1 : 1;
    }
    int order = memcmp(a, b, an < bn ? an : bn);
    return order ? order : (an > bn) - (an < bn);
}

int toolchain_version_compare(const char *a, const char *b) {
    /* Compare the numeric core first, then prerelease identifiers. */
    for (int i = 0; i < 3; i++) {
        size_t an = strcspn(a, ".-"), bn = strcspn(b, ".-");
        int order = compare_part(a, an, b, bn);
        if (order) return order;
        a += an;
        b += bn;
        if (i < 2) {
            if (*a != '.' || *b != '.') return strcmp(a, b);
            a++;
            b++;
        }
    }
    if (!*a || !*b) return (!*a) - (!*b);
    if (*a != '-' || *b != '-') return strcmp(a, b);
    a++;
    b++;
    for (;;) {
        size_t an = strcspn(a, "."), bn = strcspn(b, ".");
        int order = compare_part(a, an, b, bn);
        if (order) return order;
        a += an;
        b += bn;
        if (!*a || !*b) return (*a != 0) - (*b != 0);
        a++;
        b++;
    }
}

static const char *release_asset(void) {
#if defined(_WIN32)
    return "bbnc-windows-x64.exe";
#elif defined(__APPLE__)
    return "bbnc-macos-universal";
#elif defined(__aarch64__)
    return "bbnc-linux-arm64";
#else
    return "bbnc-linux-x64";
#endif
}

typedef struct { const char *start, *end; } JsonValue;

static const char *space(const char *p) { return p + strspn(p, " \t\r\n"); }

/* Skip a complete value so keys inside release notes or other nested objects cannot match. */
static const char *json_end(const char *p, unsigned depth) {
    if (depth > 64) return NULL;
    if (*p == '"') {
        for (++p; *p; p++) {
            if (*p == '"') return p + 1;
            if (*p == '\\' && !*++p) break;
        }
        return NULL;
    }
    if (*p == '{' || *p == '[') {
        char close = *p == '{' ? '}' : ']';
        p = space(p + 1);
        if (*p == close) return p + 1;
        for (;;) {
            if (close == '}') {
                if (*p != '"') return NULL;
                p = json_end(p, depth + 1);
                if (!p || *space(p) != ':') return NULL;
                p = space(space(p) + 1);
            }
            p = json_end(p, depth + 1);
            if (!p) return NULL;
            p = space(p);
            if (*p == close) return p + 1;
            if (*p != ',') return NULL;
            p = space(p + 1);
        }
    }
    size_t n = strcspn(p, ",]} \t\r\n");
    return n ? p + n : NULL;
}

static bool json_string_is(JsonValue v, const char *s) {
    size_t n = strlen(s);
    return v.start && *v.start == '"' && (size_t)(v.end - v.start) == n + 2 &&
           memcmp(v.start + 1, s, n) == 0;
}

/* The enclosing object has been validated by json_end. */
static JsonValue json_field(JsonValue object, const char *name) {
    if (object.start && *object.start == '{') {
        const char *p = space(object.start + 1);
        while (*p != '}') {
            JsonValue key = {p, json_end(p, 0)};
            const char *start = space(space(key.end) + 1);
            JsonValue value = {start, json_end(start, 0)};
            if (json_string_is(key, name)) return value;
            p = space(value.end);
            if (*p == ',') p = space(p + 1);
        }
    }
    return (JsonValue){0};
}

static bool has_release_files(JsonValue assets) {
    if (!assets.start || *assets.start != '[') return false;
    bool binary = false, checksum = false;
    const char *p = space(assets.start + 1);
    while (*p != ']') {
        JsonValue asset = {p, json_end(p, 0)};
        JsonValue name = json_field(asset, "name");
        binary |= json_string_is(name, release_asset());
        checksum |= json_string_is(name, "SHA256SUMS");
        if (binary && checksum) return true;
        p = space(asset.end);
        if (*p == ',') p = space(p + 1);
    }
    return false;
}

static int newest_first(const void *a, const void *b) {
    const char *left = *(char *const *)a, *right = *(char *const *)b;
    int order = toolchain_version_compare(right, left);
    return order ? order : strcmp(left, right);
}

static bool parse_releases(const char *text, Buf *out, bool include_prereleases) {
    const char *p = space(text);
    const char *end = json_end(p, 0);
    if (*p != '[' || !end || *space(end)) return false;
    Vec(char *) versions = {0};
    p = space(p + 1);
    while (*p != ']') {
        JsonValue release = {p, json_end(p, 0)};
        JsonValue tag = json_field(release, "tag_name");
        JsonValue draft = json_field(release, "draft");
        if (tag.start && *tag.start == '"' && draft.start && draft.end - draft.start == 5 &&
            memcmp(draft.start, "false", 5) == 0 && has_release_files(json_field(release, "assets"))) {
            size_t n = (size_t)(tag.end - tag.start) - 2;
            char *version = bbn_malloc(n + 1);
            memcpy(version, tag.start + 1, n);
            version[n] = 0;
            JsonValue prerelease = json_field(release, "prerelease");
            bool stable = !strchr(version, '-') && prerelease.start &&
                          prerelease.end - prerelease.start == 5 &&
                          memcmp(prerelease.start, "false", 5) == 0;
            if (toolchain_version_valid(version) && (include_prereleases || stable))
                vec_push(&versions, version);
            else
                free(version);
        }
        p = space(release.end);
        if (*p == ',') p = space(p + 1);
    }
    if (versions.len > 1) qsort(versions.items, versions.len, sizeof *versions.items, newest_first);
    for (size_t i = 0; i < versions.len; i++) {
        buf_printf(out, "%s\n", versions.items[i]);
        free(versions.items[i]);
    }
    vec_free(&versions);
    return true;
}

static int fetch(const char *url, const char *path) {
    char *curl = sys_which("curl");
    if (curl) {
        char *args[] = {curl, "-fsSL", "--max-time", "30", "-o", (char *)path, "--", (char *)url, NULL};
        int rc = proc_run(args);
        free(curl);
        return rc;
    }
#if defined(_WIN32)
    sys_setenv("BBN_FETCH_URL", url);
    sys_setenv("BBN_FETCH_PATH", path);
    char *args[] = {"powershell", "-NoProfile", "-Command",
                    "$ErrorActionPreference='Stop'; if (([Uri]$env:BBN_FETCH_URL).IsFile) {"
                    " Copy-Item -LiteralPath ([Uri]$env:BBN_FETCH_URL).LocalPath -Destination $env:BBN_FETCH_PATH"
                    "} else { Invoke-WebRequest -UseBasicParsing -TimeoutSec 30 $env:BBN_FETCH_URL -OutFile $env:BBN_FETCH_PATH }",
                    NULL};
    return proc_run(args);
#else
    char *args[] = {"wget", "-q", "-T", "30", "-O", (char *)path, "--", (char *)url, NULL};
    int rc = proc_run(args);
    if (rc < 0) fputs("error: install curl or wget to query releases\n", stderr);
    return rc;
#endif
}

int toolchain_available(Buf *out, bool include_prereleases) {
    const char *url = getenv("BIBIAN_RELEASES_URL");
    if (!url || !*url) url = "https://api.github.com/repos/LN04-kor/bibian/releases?per_page=100";
    char dir[1024];
    if (proc_temp_dir(dir, sizeof dir) != 0) {
        fputs("error: cannot create a temporary directory\n", stderr);
        return 1;
    }
    char path[1100];
    snprintf(path, sizeof path, "%s%creleases.json", dir, sys_sep());
    char *text = NULL;
    size_t len = 0;
    int rc = 1;
    if (fetch(url, path) != 0 || os_read_file(path, &text, &len) != 0)
        fputs("error: cannot fetch the Bibian release list\n", stderr);
    else if (strlen(text) != len || !parse_releases(text, out, include_prereleases))
        fputs("error: invalid Bibian release list\n", stderr);
    else
        rc = 0;
    free(text);
    proc_remove_file(path);
    proc_remove_dir(dir);
    return rc;
}

int toolchain_install(const char *prefix, const char *version) {
    char dir[1024];
    if (proc_temp_dir(dir, sizeof dir) != 0) {
        fputs("error: cannot create a temporary directory\n", stderr);
        return 1;
    }
    char script[1100];
#if defined(_WIN32)
    snprintf(script, sizeof script, "%s%cinstall.ps1", dir, sys_sep());
    char *args[] = {"powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", script, "-Managed", NULL};
#else
    snprintf(script, sizeof script, "%s%cinstall.sh", dir, sys_sep());
    char *args[] = {"sh", script, "--managed", NULL};
#endif
    int rc = 1;
    if (sys_write_file(script, (const char *)BBN_INSTALLER, sizeof BBN_INSTALLER - 1) == 0) {
        sys_setenv("BIBIAN_PREFIX", prefix);
        sys_setenv("BIBIAN_VERSION", version);
        rc = proc_run(args);
        if (rc < 0) {
            fputs("error: cannot start the Bibian installer\n", stderr);
            rc = 1;
        }
    } else {
        fputs("error: cannot write the Bibian installer\n", stderr);
    }
    proc_remove_file(script);
    proc_remove_dir(dir);
    return rc;
}

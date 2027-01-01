/*
 * android_env_wrapper.c
 *
 * Replaces getenv() and secure_getenv() completely. Reads directly from
 * `environ` and provides defaults for a fixed set of variables if they
 * are not (or empty) set.
 *
 * All internal symbols carry the prefix `android_env_wrapper_` to avoid
 * collisions with symbols of the program this file is linked into.
 *
 * Can be disabled via environment variable:
 *     ANDROID_ENV_WRAPPER_DISABLE=1
 *
 * Thread safety: initialization happens exactly once and is protected
 * against concurrent calls from multiple threads (without -lpthread,
 * using GCC/Clang __atomic builtins).
 *
 * Linking: put this .o BEFORE -lc, e.g.
 *     gcc -o program program.o android_env_wrapper.o -lc
 *
 * ---------------------------------------------------------------------
 * HOW TO ADD A NEW VARIABLE
 * ---------------------------------------------------------------------
 *
 * 1. Add an entry to `android_env_wrapper_defaults[]`:
 *
 *        { "MY_VAR", "", 0, NULL },
 *
 * 2. Write a setup function:
 *
 *        static void android_env_wrapper_setup_my_var(void) { ... }
 *
 *    Use android_env_wrapper_raw_get("MY_VAR") to check whether the
 *    variable is set, and android_env_wrapper_set_default("MY_VAR", "...")
 *    to store a default. set_default COPIES the value into the table's
 *    own buffer, so stack buffers are safe to pass.
 *
 * 3. Register the setup function in android_env_wrapper_register_setups().
 *
 * ---------------------------------------------------------------------
 * NOTES / GOTCHAS
 * ---------------------------------------------------------------------
 *
 * 1. getenv() is replaced for the ENTIRE program, including libc-internal
 *    calls.
 *
 * 2. Defaults are stored in the table's own buffers (char value[512]),
 *    NOT in `environ`. This avoids setenv() recursion and dangling
 *    pointers to stack buffers.
 *
 * 3. RECURSION GUARD: malloc()/setenv() may internally call getenv().
 *    The __thread variable android_env_wrapper_in_setup prevents
 *    deadlock: it is checked BEFORE the CAS and causes
 *    ensure_initialized() to return immediately on recursion.
 *
 * 4. NO malloc() IN SETUP: malloc() in Bionic uses pthread_once
 *    internally and can deadlock if called for the first time from
 *    inside our setup. Setup functions use stack buffers and
 *    set_default() copies into the table's own storage.
 *
 * 5. secure_getenv() is also replaced.
 *
 * 6. `environ` is read but never defined here.
 *
 * 7. Build systems with --as-needed may discard object files. The
 *    constructor below forces the linker to keep the .o.
 *
 * 8. Thread safety without -lpthread: __atomic_* builtins.
 *
 * 9. Constructor + lazy init: constructor runs before main(); lazy
 *    init inside getenv() covers early libc-internal calls.
 *
 * 10. Link order: .o BEFORE -lc.
 *
 * 11. Debug output:
 *     AEW_DBG(...)  -> always on if AEW_DEBUG is 1 (compile-time)
 *     VLOG(...)     -> only if VERBOSE is set in the environment
 *                      (checked at runtime via raw_get("VERBOSE"))
 *
 *     Note: VLOG in setup functions sees VERBOSE as set ONLY if it
 *     was set in the environment BEFORE the program started (e.g.
 *     `VERBOSE=1 ./program`). If the program itself calls
 *     setenv("VERBOSE", "1", 1) in main(), that happens AFTER the
 *     constructor has already run, so setup-time VLOG output will
 *     not appear. The DBG output is unaffected by VERBOSE.
 */

#define _GNU_SOURCE
#include <sys/stat.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <errno.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <pwd.h>

extern char **environ;

/* Set to 1 to enable AEW_DBG debug output from the wrapper itself. */
/*
#define AEW_DEBUG 1
*/

#if AEW_DEBUG
#define AEW_DBG(...) fprintf(stderr, "DBG: " __VA_ARGS__)
#else
#define AEW_DBG(...) do { } while (0)
#endif

/* ------------------------------------------------------------------ */
/* Internal helpers                                                    */
/* ------------------------------------------------------------------ */

static char *android_env_wrapper_raw_get(const char *name) {
    if (name == NULL || environ == NULL)
        return NULL;
    size_t len = strlen(name);
    for (char **e = environ; *e != NULL; e++) {
        if (strncmp(*e, name, len) == 0 && (*e)[len] == '=')
            return *e + len + 1;
    }
    return NULL;
}

static int android_env_wrapper_raw_is_set(const char *name) {
    char *v = android_env_wrapper_raw_get(name);
    return v != NULL && v[0] != '\0';
}

static int android_env_wrapper_verbose_enabled(void) {
    char *v = android_env_wrapper_raw_get("VERBOSE");
    return v != NULL && v[0] != '\0';
}

#define ANDROID_ENV_WRAPPER_VLOG(...) do { \
    if (android_env_wrapper_verbose_enabled()) \
        fprintf(stderr, "VLOG: " __VA_ARGS__); \
} while (0)

static int android_env_wrapper_dir_exists(const char *path) {
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

static int android_env_wrapper_file_exists(const char *path) {
    struct stat st;
    return stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

/* ------------------------------------------------------------------ */
/* Defaults table - each entry owns its value buffer                   */
/* ------------------------------------------------------------------ */

#define AEW_MAX_VALUE 512

struct android_env_wrapper_entry {
    const char *name;
    char value[AEW_MAX_VALUE];
    int has_value;
    void (*setup)(void);
};

static struct android_env_wrapper_entry android_env_wrapper_defaults[] = {
    { "HOME",          "", 0, NULL },
    { "TERM",          "", 0, NULL },
    { "TERMINFO",      "", 0, NULL },
    { "TMUX_TMPDIR",   "", 0, NULL },
    { "SSL_CERT_FILE", "", 0, NULL },
    { "VIMRUNTIME",    "", 0, NULL },
    { NULL, "", 0, NULL }
};

static void android_env_wrapper_setup_home(void);
static void android_env_wrapper_setup_term(void);
static void android_env_wrapper_setup_terminfo(void);
static void android_env_wrapper_setup_tmux_tmpdir(void);
static void android_env_wrapper_setup_ssl_cert_file(void);
static void android_env_wrapper_setup_vimruntime(void);

static void android_env_wrapper_register_setups(void) {
    for (struct android_env_wrapper_entry *e = android_env_wrapper_defaults;
         e->name != NULL; e++) {
        if (strcmp(e->name, "HOME") == 0)
            e->setup = android_env_wrapper_setup_home;
        else if (strcmp(e->name, "TERM") == 0)
            e->setup = android_env_wrapper_setup_term;
        else if (strcmp(e->name, "TERMINFO") == 0)
            e->setup = android_env_wrapper_setup_terminfo;
        else if (strcmp(e->name, "TMUX_TMPDIR") == 0)
            e->setup = android_env_wrapper_setup_tmux_tmpdir;
        else if (strcmp(e->name, "SSL_CERT_FILE") == 0)
            e->setup = android_env_wrapper_setup_ssl_cert_file;
        else if (strcmp(e->name, "VIMRUNTIME") == 0)
            e->setup = android_env_wrapper_setup_vimruntime;
    }
}

/*
 * Store a default value in the table. COPIES the string into the
 * table's own buffer, so callers may pass stack buffers safely.
 */
static int android_env_wrapper_set_default(const char *name,
                                           const char *value) {
    for (struct android_env_wrapper_entry *e = android_env_wrapper_defaults;
         e->name != NULL; e++) {
        if (strcmp(e->name, name) == 0) {
            if (value == NULL) {
                e->has_value = 0;
                e->value[0] = '\0';
            } else {
                snprintf(e->value, sizeof(e->value), "%s", value);
                e->has_value = 1;
            }
            AEW_DBG("set_default: %s = %s\n", name, e->value);
            ANDROID_ENV_WRAPPER_VLOG("set_default: %s = %s\n", name, e->value);
            return 1;
        }
    }
    AEW_DBG("set_default: %s NOT FOUND\n", name);
    ANDROID_ENV_WRAPPER_VLOG("set_default: %s NOT FOUND\n", name);
    return 0;
}

/* ------------------------------------------------------------------ */
/* Setup functions - NO malloc() here                                  */
/* ------------------------------------------------------------------ */

static void android_env_wrapper_setup_home(void) {
    char *home = android_env_wrapper_raw_get("HOME");
    if (home != NULL && home[0] != '\0' && strcmp(home, "/") != 0) {
        AEW_DBG("setup_home: already set to %s\n", home);
        ANDROID_ENV_WRAPPER_VLOG("setup_home: already set to %s\n", home);
        return;
    }

    char user_home[256];
    user_home[0] = '\0';

    struct passwd *pw = getpwuid(getuid());
    if (pw != NULL && pw->pw_name != NULL && pw->pw_name[0] != '\0') {
        snprintf(user_home, sizeof(user_home),
                 "/data/local/tmp/sysroot/home/%s", pw->pw_name);
    }

    char *tmpdir = android_env_wrapper_raw_get("TMUX_TMPDIR");
    const char *candidates[4];
    int n = 0;
    if (user_home[0] != '\0')
        candidates[n++] = user_home;
    candidates[n++] = "/data/local/tmp";
    if (tmpdir != NULL && tmpdir[0] != '\0')
        candidates[n++] = tmpdir;
    candidates[n] = NULL;

    for (int i = 0; candidates[i] != NULL; i++) {
        if (android_env_wrapper_dir_exists(candidates[i])) {
            AEW_DBG("setup_home: using %s\n", candidates[i]);
            ANDROID_ENV_WRAPPER_VLOG("setup_home: using %s\n", candidates[i]);
            android_env_wrapper_set_default("HOME", candidates[i]);
            return;
        }
        AEW_DBG("setup_home: candidate %s does not exist\n", candidates[i]);
        ANDROID_ENV_WRAPPER_VLOG("setup_home: candidate %s does not exist\n",
                                 candidates[i]);
    }
    AEW_DBG("setup_home: no suitable directory found\n");
    ANDROID_ENV_WRAPPER_VLOG("setup_home: no suitable directory found\n");
    android_env_wrapper_set_default("HOME", "/data/local/tmp");
}

static void android_env_wrapper_setup_term(void) {
    AEW_DBG("setup_term: raw_is_set=%d\n",
            android_env_wrapper_raw_is_set("TERM"));
    ANDROID_ENV_WRAPPER_VLOG("setup_term: raw_is_set=%d\n",
                             android_env_wrapper_raw_is_set("TERM"));
    if (android_env_wrapper_raw_is_set("TERM"))
        return;
    android_env_wrapper_set_default("TERM", "xterm-256color");
}

static void android_env_wrapper_setup_terminfo(void) {
    if (android_env_wrapper_raw_is_set("TERMINFO")) {
        AEW_DBG("setup_terminfo: already set to %s\n",
                android_env_wrapper_raw_get("TERMINFO"));
        ANDROID_ENV_WRAPPER_VLOG("setup_terminfo: already set to %s\n",
                                 android_env_wrapper_raw_get("TERMINFO"));
        return;
    }

    static const char *candidates[] = {
        "/data/local/tmp/usr/share/terminfo",
        "/data/local/tmp/sysroot/etc/terminfo",
        "/system/etc/terminfo",
        "/system_ext/etc/terminfo",
        "/product/etc/terminfo",
        NULL
    };

    for (int i = 0; candidates[i] != NULL; i++) {
        if (android_env_wrapper_dir_exists(candidates[i])) {
            AEW_DBG("setup_terminfo: using %s\n", candidates[i]);
            ANDROID_ENV_WRAPPER_VLOG("setup_terminfo: using %s\n",
                                     candidates[i]);
            android_env_wrapper_set_default("TERMINFO", candidates[i]);
            return;
        }
    }
    AEW_DBG("setup_terminfo: no suitable directory found\n");
    ANDROID_ENV_WRAPPER_VLOG("setup_terminfo: no suitable directory found\n");
}

static void android_env_wrapper_setup_ssl_cert_file(void) {
    if (android_env_wrapper_raw_get("SSL_CERT_FILE") != NULL) {
        AEW_DBG("setup_ssl_cert_file: already set to %s\n",
                android_env_wrapper_raw_get("SSL_CERT_FILE"));
        ANDROID_ENV_WRAPPER_VLOG("setup_ssl_cert_file: already set to %s\n",
                                 android_env_wrapper_raw_get("SSL_CERT_FILE"));
        return;
    }

    static const char *candidates[] = {
        "./ca-certificates.crt",
        "/etc/security/ca-certificates.crt",
        "/data/local/tmp/sysroot/etc/security/ca-certificates.crt",
        NULL
    };

    for (int i = 0; candidates[i] != NULL; i++) {
        if (android_env_wrapper_file_exists(candidates[i])) {
            AEW_DBG("setup_ssl_cert_file: using %s\n", candidates[i]);
            ANDROID_ENV_WRAPPER_VLOG("setup_ssl_cert_file: using %s\n",
                                     candidates[i]);
            android_env_wrapper_set_default("SSL_CERT_FILE", candidates[i]);
            return;
        }
    }
    AEW_DBG("setup_ssl_cert_file: no suitable file found\n");
    ANDROID_ENV_WRAPPER_VLOG("setup_ssl_cert_file: no suitable file found\n");
}

static void android_env_wrapper_setup_vimruntime(void) {
    AEW_DBG("setup_vimruntime: enter\n");
    ANDROID_ENV_WRAPPER_VLOG("setup_vimruntime: enter\n");
    if (android_env_wrapper_raw_get("VIMRUNTIME") != NULL) {
        AEW_DBG("setup_vimruntime: already set\n");
        ANDROID_ENV_WRAPPER_VLOG("setup_vimruntime: already set\n");
        return;
    }

    char *home = android_env_wrapper_raw_get("HOME");
    AEW_DBG("setup_vimruntime: raw HOME=%s\n", home ? home : "(null)");
    ANDROID_ENV_WRAPPER_VLOG("setup_vimruntime: raw HOME=%s\n",
                             home ? home : "(null)");

    char home_vim[512];
    int have_home_vim = 0;

    if (home != NULL) {
        size_t needed = strlen(home) + strlen("/vim") + 1;
        if (needed < sizeof(home_vim)) {
            snprintf(home_vim, sizeof(home_vim), "%s/vim", home);
            struct stat st;
            if (stat(home_vim, &st) == 0 && S_ISDIR(st.st_mode))
                have_home_vim = 1;
        } else {
            AEW_DBG("setup_vimruntime: HOME too long, skipping\n");
            ANDROID_ENV_WRAPPER_VLOG("setup_vimruntime: HOME too long, skipping\n");
        }
    }

    const char *candidates[8];
    int n = 0;
    candidates[n++] = "./vim";
    if (have_home_vim)
        candidates[n++] = home_vim;
    candidates[n++] = "/data/local/tmp/sysroot/usr/share/vim";
    candidates[n++] = "/system/usr/share/vim";
    candidates[n++] = "/system_ext/usr/share/vim";
    candidates[n++] = "/product/usr/share/vim";
    candidates[n] = NULL;

    for (int i = 0; candidates[i] != NULL; i++) {
        if (android_env_wrapper_dir_exists(candidates[i])) {
            AEW_DBG("setup_vimruntime: using %s\n", candidates[i]);
            ANDROID_ENV_WRAPPER_VLOG("setup_vimruntime: using %s\n",
                                     candidates[i]);
            android_env_wrapper_set_default("VIMRUNTIME", candidates[i]);
            AEW_DBG("setup_vimruntime: done (found)\n");
            ANDROID_ENV_WRAPPER_VLOG("setup_vimruntime: done (found)\n");
            return;
        }
    }
    AEW_DBG("setup_vimruntime: done (not found)\n");
    ANDROID_ENV_WRAPPER_VLOG("setup_vimruntime: done (not found)\n");
}

static int android_env_wrapper_can_create_socket(const char *dir) {
    struct sockaddr_un addr;
    char path[sizeof(addr.sun_path)];
    int fd;

    if (snprintf(path, sizeof(path), "%s/.tmux_sock_test_%ld",
                 dir, (long)getpid()) >= (int)sizeof(path))
        return 0;

    fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0)
        return 0;

    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, path, sizeof(addr.sun_path) - 1);

    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        close(fd);
        return 0;
    }

    close(fd);
    unlink(path);
    return 1;
}

static void android_env_wrapper_setup_tmux_tmpdir(void) {
    if (android_env_wrapper_raw_is_set("TMUX_TMPDIR")) {
        AEW_DBG("setup_tmux_tmpdir: already set to %s\n",
                android_env_wrapper_raw_get("TMUX_TMPDIR"));
        ANDROID_ENV_WRAPPER_VLOG("setup_tmux_tmpdir: already set to %s\n",
                                 android_env_wrapper_raw_get("TMUX_TMPDIR"));
        return;
    }

    static const char *tmp_vars[] = { "TMPDIR", "TMP", NULL };
    for (int i = 0; tmp_vars[i] != NULL; i++) {
        char *val = android_env_wrapper_raw_get(tmp_vars[i]);
        if (val == NULL || val[0] == '\0')
            continue;
        if (!android_env_wrapper_dir_exists(val)) {
            AEW_DBG("setup_tmux_tmpdir: %s=%s does not exist\n",
                    tmp_vars[i], val);
            ANDROID_ENV_WRAPPER_VLOG("setup_tmux_tmpdir: %s=%s does not exist\n",
                                     tmp_vars[i], val);
            continue;
        }
        if (!android_env_wrapper_can_create_socket(val)) {
            AEW_DBG("setup_tmux_tmpdir: %s=%s unusable\n",
                    tmp_vars[i], val);
            ANDROID_ENV_WRAPPER_VLOG("setup_tmux_tmpdir: %s=%s unusable\n",
                                     tmp_vars[i], val);
            continue;
        }
        AEW_DBG("setup_tmux_tmpdir: using %s (from %s)\n",
                val, tmp_vars[i]);
        ANDROID_ENV_WRAPPER_VLOG("setup_tmux_tmpdir: using %s (from %s)\n",
                                 val, tmp_vars[i]);
        android_env_wrapper_set_default("TMUX_TMPDIR", val);
        return;
    }

    static const char *candidates[] = {
        "/tmp",
        "/data/local/tmp/sysroot/var/tmp",
        "/data/local/tmp",
        NULL
    };

    for (int i = 0; candidates[i] != NULL; i++) {
        if (!android_env_wrapper_dir_exists(candidates[i])) {
            AEW_DBG("setup_tmux_tmpdir: candidate %s does not exist\n",
                    candidates[i]);
            ANDROID_ENV_WRAPPER_VLOG(
                "setup_tmux_tmpdir: candidate %s does not exist\n",
                candidates[i]);
            continue;
        }
        if (!android_env_wrapper_can_create_socket(candidates[i])) {
            AEW_DBG("setup_tmux_tmpdir: candidate %s unusable\n",
                    candidates[i]);
            ANDROID_ENV_WRAPPER_VLOG(
                "setup_tmux_tmpdir: candidate %s unusable\n",
                candidates[i]);
            continue;
        }
        AEW_DBG("setup_tmux_tmpdir: using %s\n", candidates[i]);
        ANDROID_ENV_WRAPPER_VLOG("setup_tmux_tmpdir: using %s\n",
                                 candidates[i]);
        android_env_wrapper_set_default("TMUX_TMPDIR", candidates[i]);
        return;
    }
    AEW_DBG("setup_tmux_tmpdir: no suitable directory found\n");
    ANDROID_ENV_WRAPPER_VLOG("setup_tmux_tmpdir: no suitable directory found\n");
}

/* ------------------------------------------------------------------ */
/* Disable switch                                                      */
/* ------------------------------------------------------------------ */

static int android_env_wrapper_disabled(void) {
    char *v = android_env_wrapper_raw_get("ANDROID_ENV_WRAPPER_DISABLE");
    return v != NULL && v[0] != '\0' && strcmp(v, "0") != 0;
}

/* ------------------------------------------------------------------ */
/* Thread-safe one-time initialization                                 */
/* ------------------------------------------------------------------ */

#if defined(__GNUC__) || defined(__clang__)
#define AEW_ATOMIC_LOAD(p)      __atomic_load_n((p), __ATOMIC_ACQUIRE)
#define AEW_ATOMIC_STORE(p, v)  __atomic_store_n((p), (v), __ATOMIC_RELEASE)
#define AEW_ATOMIC_CAS(p, o, n) \
    __atomic_compare_exchange_n((p), (o), (n), 0, \
                                __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)
#else
#define AEW_ATOMIC_LOAD(p)      (*(p))
#define AEW_ATOMIC_STORE(p, v)  (*(p) = (v))
#define AEW_ATOMIC_CAS(p, o, n) \
    ((*(p) == *(o)) ? (*(p) = (n), 1) : (*(o) = *(p), 0))
#endif

static volatile int android_env_wrapper_state = 0;
static __thread int android_env_wrapper_in_setup = 0;

static void android_env_wrapper_do_init(void) {
    AEW_DBG("do_init: start\n");
    ANDROID_ENV_WRAPPER_VLOG("do_init: start\n");
    android_env_wrapper_register_setups();

    for (struct android_env_wrapper_entry *e = android_env_wrapper_defaults;
         e->name != NULL; e++) {
        if (e->setup != NULL) {
            AEW_DBG("do_init: calling setup for %s\n", e->name);
            ANDROID_ENV_WRAPPER_VLOG("do_init: calling setup for %s\n", e->name);
            e->setup();
        }
    }
    AEW_DBG("do_init: end\n");
    ANDROID_ENV_WRAPPER_VLOG("do_init: end\n");
}

static void android_env_wrapper_ensure_initialized(void) {
    if (AEW_ATOMIC_LOAD(&android_env_wrapper_state) == 2)
        return;

    AEW_DBG("ensure_initialized: state=%d in_setup=%d\n",
            android_env_wrapper_state, android_env_wrapper_in_setup);

    if (android_env_wrapper_in_setup) {
        AEW_DBG("ensure_initialized: recursion detected, returning\n");
        return;
    }

    if (android_env_wrapper_disabled()) {
        AEW_DBG("ensure_initialized: disabled via ANDROID_ENV_WRAPPER_DISABLE\n");
        AEW_ATOMIC_STORE(&android_env_wrapper_state, 2);
        return;
    }

    int expected = 0;
    if (AEW_ATOMIC_CAS(&android_env_wrapper_state, &expected, 1)) {
        android_env_wrapper_in_setup = 1;
        android_env_wrapper_do_init();
        android_env_wrapper_in_setup = 0;
        AEW_ATOMIC_STORE(&android_env_wrapper_state, 2);
    } else {
        while (AEW_ATOMIC_LOAD(&android_env_wrapper_state) != 2) {
        }
    }
}

/* ------------------------------------------------------------------ */
/* Anchor symbol against --as-needed                                   */
/* ------------------------------------------------------------------ */

__attribute__((constructor))
static void android_env_wrapper_anchor(void) {
    AEW_DBG("constructor called, state=%d\n", android_env_wrapper_state);
    android_env_wrapper_ensure_initialized();
    AEW_DBG("constructor done, state=%d\n", android_env_wrapper_state);
}

void android_env_wrapper_force_link(void) {
    android_env_wrapper_ensure_initialized();
}

/* ------------------------------------------------------------------ */
/* getenv / secure_getenv replacement                                  */
/* ------------------------------------------------------------------ */

static char *android_env_wrapper_lookup(const char *name) {
    char *v = android_env_wrapper_raw_get(name);
    if (v != NULL)
        return v;

    for (struct android_env_wrapper_entry *e = android_env_wrapper_defaults;
         e->name != NULL; e++) {
        if (strcmp(e->name, name) == 0) {
            if (e->has_value) {
                AEW_DBG("lookup: %s -> table=%s\n", name, e->value);
                return e->value;
            }
            return NULL;
        }
    }
    return NULL;
}

char *getenv(const char *name) {
    android_env_wrapper_ensure_initialized();
    return android_env_wrapper_lookup(name);
}

char *secure_getenv(const char *name) {
    if (getuid() != geteuid() || getgid() != getegid())
        return NULL;
    android_env_wrapper_ensure_initialized();
    return android_env_wrapper_lookup(name);
}


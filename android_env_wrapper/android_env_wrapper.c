/*
 * android_env_wrapper.c
 *
 * Sets default values for a fixed set of environment variables by
 * calling setenv() from a constructor function. The constructor runs
 * automatically before main(), so the defaults are in place when the
 * program starts. No changes to the target program's source code are
 * needed - just link this object file.
 *
 * All internal symbols carry the prefix `android_env_wrapper_` to avoid
 * collisions with symbols of the program this file is linked into.
 *
 * Can be disabled via environment variable:
 *     ANDROID_ENV_WRAPPER_DISABLE=1
 *
 * Linking: put this .o anywhere on the link command line, e.g.
 *     gcc -o program program.o android_env_wrapper.o
 *
 * The constructor is placed in .init_array, which the linker always
 * keeps. No special flags like --no-as-needed are required.
 *
 * Credits
 *   This source code was written with the help of https://chat.deepseek.com/
 * 
 * History
 *   02.01.2026 1.0.0
 *     initial version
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
 *    variable is already set in the real environment, and use
 *    android_env_wrapper_set_default("MY_VAR", "...") to set a default.
 *    set_default() calls setenv() if the variable is not already set.
 *
 * 3. Register the setup function in android_env_wrapper_register_setups().
 *
 * That's it - no other changes needed.
 *
 * ---------------------------------------------------------------------
 * NOTES / GOTCHAS
 * ---------------------------------------------------------------------
 *
 * 1. WHY CONSTRUCTOR + setenv() INSTEAD OF OVERRIDING getenv():
 *    Some programs (e.g. vim, links) do not use getenv() to read the
 *    environment. They read `environ` directly or maintain their own
 *    environment snapshot. Overriding getenv() has no effect on them.
 *    Calling setenv() from a constructor modifies `environ` itself,
 *    so ALL programs see the defaults - regardless of how they read
 *    the environment.
 *
 * 2. CONSTRUCTOR EXECUTION ORDER:
 *    Constructors in .init_array are called by the dynamic linker
 *    (or by the C runtime for static binaries) BEFORE main().
 *    The order among multiple constructors follows link order.
 *    setenv() is safe to call from a constructor because libc is
 *    already initialized at that point.
 *
 * 3. NO getenv() OVERRIDE:
 *    This file no longer defines getenv() or secure_getenv().
 *    The original libc functions are used everywhere.
 *
 * 4. NO TABLE VALUES:
 *    The defaults table is only used to hold the setup function
 *    pointers. The actual environment is always `environ`.
 *
 * 5. NO malloc() IN SETUP:
 *    malloc() in Bionic uses pthread_once internally and can deadlock
 *    if called for the first time from inside our setup. Setup
 *    functions avoid malloc() and use stack buffers.
 *
 * 6. DISABLE SWITCH:
 *    ANDROID_ENV_WRAPPER_DISABLE=1 (or any non-empty value except "0")
 *    disables all default-setting.
 *
 * 7. DEBUG OUTPUT - TWO SEPARATE CHANNELS:
 *
 *    DBG:  Compile-time controlled by AEW_DEBUG (1 = on, 0 = off).
 *          Contains ALL diagnostic details: raw_is_set results,
 *          candidate checks, errors, setenv failures, internal state.
 *          Intended for debugging the wrapper itself.
 *
 *    VLOG: Runtime controlled by the VERBOSE environment variable.
 *          Contains one line per variable:
 *            - if set:         "VAR=value (reason)"
 *            - if already set: "VAR=value (already set, kept)"
 *          Intended as concise, user-visible logging of what the
 *          wrapper actually did (or intentionally did not do).
 *
 *    VLOG in the constructor sees VERBOSE as set ONLY if it was set
 *    in the environment BEFORE the program started (e.g.
 *    `VERBOSE=1 ./program`). If the program itself calls
 *    setenv("VERBOSE", "1", 1) in main(), that happens AFTER the
 *    constructor has already run, so setup-time VLOG output will
 *    not appear. The DBG output is unaffected by VERBOSE.
 *
 * 8. AS-NEEDED:
 *    The constructor is referenced by .init_array, so the linker
 *    keeps the object file even with -Wl,--as-needed.
 *
 * 9. LINK ORDER:
 *    This file does not override any libc symbol, so link order
 *    does not matter for correctness.
 *
 * 10. STATIC LINKING:
 *     Works. The constructor runs from the C runtime startup code
 *     before main().
 *
 * 11. HOME=/ HANDLING:
 *     setup_home() treats HOME=/ as invalid (no write permission for
 *     normal users). But set_default() would not overwrite it because
 *     raw_is_set("HOME") is true (HOME=/ is non-empty). Therefore
 *     setup_home() explicitly calls unsetenv("HOME") when HOME=/ is
 *     detected, so set_default() can then set the replacement.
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
/* Defaults table                                                      */
/* ------------------------------------------------------------------ */

struct android_env_wrapper_entry {
    const char *name;
    char value[1];     /* unused, kept for documentation */
    int has_value;     /* unused, kept for documentation */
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
 * Set a default value via setenv(). Does nothing if the variable is
 * already set (non-empty) in the real environment.
 *
 * VLOG is emitted HERE for the "already set" case.
 * The caller emits VLOG for the "set now" case via vlog_set().
 *
 * Returns 1 if setenv() was called, 0 otherwise.
 */
static int android_env_wrapper_set_default(const char *name,
                                           const char *value) {
    if (name == NULL || value == NULL)
        return 0;

    if (android_env_wrapper_raw_is_set(name)) {
        char *existing = android_env_wrapper_raw_get(name);
        AEW_DBG("set_default: %s already set to \"%s\", skipping\n",
                name, existing);
        ANDROID_ENV_WRAPPER_VLOG("%s=%s (already set, kept)\n",
                                 name, existing);
        return 0;
    }

    if (setenv(name, value, 1) != 0) {
        AEW_DBG("set_default: setenv(%s=%s) failed: %s\n",
                name, value, strerror(errno));
        return 0;
    }

    AEW_DBG("set_default: setenv(%s=%s) succeeded\n", name, value);
    return 1;
}

/* Convenience wrapper for VLOG when a variable was actually set. */
static void android_env_wrapper_vlog_set(const char *name,
                                         const char *value,
                                         const char *reason) {
    ANDROID_ENV_WRAPPER_VLOG("%s=%s (%s)\n", name, value, reason);
}

/* ------------------------------------------------------------------ */
/* Setup functions - NO malloc() here                                  */
/* ------------------------------------------------------------------ */

static void android_env_wrapper_setup_home(void) {
    AEW_DBG("setup_home: raw HOME=\"%s\"\n",
            android_env_wrapper_raw_get("HOME")
                ? android_env_wrapper_raw_get("HOME") : "(null)");

    char *home = android_env_wrapper_raw_get("HOME");
    if (home != NULL && home[0] != '\0' && strcmp(home, "/") != 0) {
        AEW_DBG("setup_home: already valid, nothing to do\n");
        ANDROID_ENV_WRAPPER_VLOG("HOME=%s (already set, kept)\n", home);
        return;
    }

    /*
     * HOME is unset, empty, or "/". In the "/" case, setenv() would
     * not overwrite it because raw_is_set("HOME") is true (HOME=/
     * is non-empty). Explicitly unset it first so set_default() can
     * set the replacement.
     */
    if (home != NULL && strcmp(home, "/") == 0) {
        AEW_DBG("setup_home: HOME=/ is not usable, unsetting it\n");
        ANDROID_ENV_WRAPPER_VLOG("HOME=/ is not usable, unsetting it\n");
        unsetenv("HOME");
    }

    char user_home[256];
    user_home[0] = '\0';

    struct passwd *pw = getpwuid(getuid());
    if (pw != NULL && pw->pw_name != NULL && pw->pw_name[0] != '\0') {
        snprintf(user_home, sizeof(user_home),
                 "/data/local/tmp/sysroot/home/%s", pw->pw_name);
        AEW_DBG("setup_home: passwd home candidate \"%s\"\n", user_home);
    } else {
        AEW_DBG("setup_home: getpwuid failed, no passwd home\n");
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
        AEW_DBG("setup_home: checking candidate \"%s\"\n", candidates[i]);
        if (android_env_wrapper_dir_exists(candidates[i])) {
            AEW_DBG("setup_home: candidate \"%s\" exists\n", candidates[i]);
            if (android_env_wrapper_set_default("HOME", candidates[i]))
                android_env_wrapper_vlog_set("HOME", candidates[i],
                                             "default, directory exists");
            return;
        }
        AEW_DBG("setup_home: candidate \"%s\" does not exist\n",
                candidates[i]);
    }

    AEW_DBG("setup_home: no suitable directory, falling back to /data/local/tmp\n");
    if (android_env_wrapper_set_default("HOME", "/data/local/tmp"))
        android_env_wrapper_vlog_set("HOME", "/data/local/tmp",
                                     "fallback, no candidate existed");
}

static void android_env_wrapper_setup_term(void) {
    AEW_DBG("setup_term: raw TERM=\"%s\"\n",
            android_env_wrapper_raw_get("TERM")
                ? android_env_wrapper_raw_get("TERM") : "(null)");

    if (android_env_wrapper_raw_is_set("TERM")) {
        AEW_DBG("setup_term: already set, nothing to do\n");
        ANDROID_ENV_WRAPPER_VLOG("TERM=%s (already set, kept)\n",
                                 android_env_wrapper_raw_get("TERM"));
        return;
    }

    AEW_DBG("setup_term: TERM not set, using default xterm-256color\n");
    if (android_env_wrapper_set_default("TERM", "xterm-256color"))
        android_env_wrapper_vlog_set("TERM", "xterm-256color",
                                     "default, TERM not set");
}

static void android_env_wrapper_setup_terminfo(void) {
    AEW_DBG("setup_terminfo: raw TERMINFO=\"%s\"\n",
            android_env_wrapper_raw_get("TERMINFO")
                ? android_env_wrapper_raw_get("TERMINFO") : "(null)");

    if (android_env_wrapper_raw_is_set("TERMINFO")) {
        AEW_DBG("setup_terminfo: already set, nothing to do\n");
        ANDROID_ENV_WRAPPER_VLOG("TERMINFO=%s (already set, kept)\n",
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
        AEW_DBG("setup_terminfo: checking candidate \"%s\"\n", candidates[i]);
        if (android_env_wrapper_dir_exists(candidates[i])) {
            AEW_DBG("setup_terminfo: candidate \"%s\" exists\n", candidates[i]);
            if (android_env_wrapper_set_default("TERMINFO", candidates[i]))
                android_env_wrapper_vlog_set("TERMINFO", candidates[i],
                                             "default, directory exists");
            return;
        }
        AEW_DBG("setup_terminfo: candidate \"%s\" does not exist\n",
                candidates[i]);
    }

    AEW_DBG("setup_terminfo: no suitable directory found\n");
}

static void android_env_wrapper_setup_ssl_cert_file(void) {
    AEW_DBG("setup_ssl_cert_file: raw SSL_CERT_FILE=\"%s\"\n",
            android_env_wrapper_raw_get("SSL_CERT_FILE")
                ? android_env_wrapper_raw_get("SSL_CERT_FILE") : "(null)");

    if (android_env_wrapper_raw_get("SSL_CERT_FILE") != NULL) {
        AEW_DBG("setup_ssl_cert_file: already set, nothing to do\n");
        ANDROID_ENV_WRAPPER_VLOG("SSL_CERT_FILE=%s (already set, kept)\n",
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
        AEW_DBG("setup_ssl_cert_file: checking candidate \"%s\"\n",
                candidates[i]);
        if (android_env_wrapper_file_exists(candidates[i])) {
            AEW_DBG("setup_ssl_cert_file: candidate \"%s\" exists\n",
                    candidates[i]);
            if (android_env_wrapper_set_default("SSL_CERT_FILE",
                                                 candidates[i]))
                android_env_wrapper_vlog_set("SSL_CERT_FILE",
                                             candidates[i],
                                             "default, file exists");
            return;
        }
        AEW_DBG("setup_ssl_cert_file: candidate \"%s\" does not exist\n",
                candidates[i]);
    }

    AEW_DBG("setup_ssl_cert_file: no suitable file found\n");
}

static void android_env_wrapper_setup_vimruntime(void) {
    AEW_DBG("setup_vimruntime: raw VIMRUNTIME=\"%s\"\n",
            android_env_wrapper_raw_get("VIMRUNTIME")
                ? android_env_wrapper_raw_get("VIMRUNTIME") : "(null)");

    if (android_env_wrapper_raw_get("VIMRUNTIME") != NULL) {
        AEW_DBG("setup_vimruntime: already set, nothing to do\n");
        ANDROID_ENV_WRAPPER_VLOG("VIMRUNTIME=%s (already set, kept)\n",
                                 android_env_wrapper_raw_get("VIMRUNTIME"));
        return;
    }

    char *home = android_env_wrapper_raw_get("HOME");
    AEW_DBG("setup_vimruntime: raw HOME=\"%s\"\n",
            home ? home : "(null)");

    char home_vim[512];
    int have_home_vim = 0;

    if (home != NULL) {
        size_t needed = strlen(home) + strlen("/vim") + 1;
        if (needed < sizeof(home_vim)) {
            snprintf(home_vim, sizeof(home_vim), "%s/vim", home);
            AEW_DBG("setup_vimruntime: checking \"%s\"\n", home_vim);
            struct stat st;
            if (stat(home_vim, &st) == 0 && S_ISDIR(st.st_mode)) {
                have_home_vim = 1;
                AEW_DBG("setup_vimruntime: \"%s\" exists\n", home_vim);
            } else {
                AEW_DBG("setup_vimruntime: \"%s\" does not exist\n",
                        home_vim);
            }
        } else {
            AEW_DBG("setup_vimruntime: HOME too long, skipping\n");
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
        AEW_DBG("setup_vimruntime: checking candidate \"%s\"\n",
                candidates[i]);
        if (android_env_wrapper_dir_exists(candidates[i])) {
            AEW_DBG("setup_vimruntime: candidate \"%s\" exists\n",
                    candidates[i]);
            if (android_env_wrapper_set_default("VIMRUNTIME",
                                                 candidates[i]))
                android_env_wrapper_vlog_set("VIMRUNTIME", candidates[i],
                                             "default, directory exists");
            return;
        }
        AEW_DBG("setup_vimruntime: candidate \"%s\" does not exist\n",
                candidates[i]);
    }

    AEW_DBG("setup_vimruntime: no suitable directory found\n");
}

static int android_env_wrapper_can_create_socket(const char *dir) {
    struct sockaddr_un addr;
    char path[sizeof(addr.sun_path)];
    int fd;

    if (snprintf(path, sizeof(path), "%s/.tmux_sock_test_%ld",
                 dir, (long)getpid()) >= (int)sizeof(path)) {
        AEW_DBG("can_create_socket: path too long for %s\n", dir);
        return 0;
    }

    fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) {
        AEW_DBG("can_create_socket: socket() in %s failed: %s\n",
                dir, strerror(errno));
        return 0;
    }

    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, path, sizeof(addr.sun_path) - 1);

    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        AEW_DBG("can_create_socket: bind() in %s failed: %s\n",
                dir, strerror(errno));
        close(fd);
        return 0;
    }

    close(fd);
    if (unlink(path) != 0)
        AEW_DBG("can_create_socket: unlink() of %s failed: %s\n",
                path, strerror(errno));
    return 1;
}

static void android_env_wrapper_setup_tmux_tmpdir(void) {
    AEW_DBG("setup_tmux_tmpdir: raw TMUX_TMPDIR=\"%s\"\n",
            android_env_wrapper_raw_get("TMUX_TMPDIR")
                ? android_env_wrapper_raw_get("TMUX_TMPDIR") : "(null)");

    if (android_env_wrapper_raw_is_set("TMUX_TMPDIR")) {
        AEW_DBG("setup_tmux_tmpdir: already set, nothing to do\n");
        ANDROID_ENV_WRAPPER_VLOG("TMUX_TMPDIR=%s (already set, kept)\n",
                                 android_env_wrapper_raw_get("TMUX_TMPDIR"));
        return;
    }

    static const char *tmp_vars[] = { "TMPDIR", "TMP", NULL };
    for (int i = 0; tmp_vars[i] != NULL; i++) {
        char *val = android_env_wrapper_raw_get(tmp_vars[i]);
        if (val == NULL || val[0] == '\0') {
            AEW_DBG("setup_tmux_tmpdir: %s not set, skipping\n",
                    tmp_vars[i]);
            continue;
        }
        AEW_DBG("setup_tmux_tmpdir: %s=\"%s\", checking\n",
                tmp_vars[i], val);

        if (!android_env_wrapper_dir_exists(val)) {
            AEW_DBG("setup_tmux_tmpdir: %s=\"%s\" not a directory\n",
                    tmp_vars[i], val);
            continue;
        }
        if (!android_env_wrapper_can_create_socket(val)) {
            AEW_DBG("setup_tmux_tmpdir: %s=\"%s\" socket test failed\n",
                    tmp_vars[i], val);
            continue;
        }
        if (android_env_wrapper_set_default("TMUX_TMPDIR", val))
            android_env_wrapper_vlog_set("TMUX_TMPDIR", val,
                                         "from TMPDIR/TMP");
        return;
    }

    static const char *candidates[] = {
        "/tmp",
        "/data/local/tmp/sysroot/var/tmp",
        "/data/local/tmp",
        NULL
    };

    for (int i = 0; candidates[i] != NULL; i++) {
        AEW_DBG("setup_tmux_tmpdir: checking candidate \"%s\"\n",
                candidates[i]);
        if (!android_env_wrapper_dir_exists(candidates[i])) {
            AEW_DBG("setup_tmux_tmpdir: candidate \"%s\" does not exist\n",
                    candidates[i]);
            continue;
        }
        if (!android_env_wrapper_can_create_socket(candidates[i])) {
            AEW_DBG("setup_tmux_tmpdir: candidate \"%s\" socket test failed\n",
                    candidates[i]);
            continue;
        }
        if (android_env_wrapper_set_default("TMUX_TMPDIR", candidates[i]))
            android_env_wrapper_vlog_set("TMUX_TMPDIR", candidates[i],
                                         "fallback, socket test ok");
        return;
    }

    AEW_DBG("setup_tmux_tmpdir: no suitable directory found\n");
}

/* ------------------------------------------------------------------ */
/* Disable switch                                                      */
/* ------------------------------------------------------------------ */

static int android_env_wrapper_disabled(void) {
    char *v = android_env_wrapper_raw_get("ANDROID_ENV_WRAPPER_DISABLE");
    return v != NULL && v[0] != '\0' && strcmp(v, "0") != 0;
}

/* ------------------------------------------------------------------ */
/* Initialization                                                      */
/* ------------------------------------------------------------------ */

static void android_env_wrapper_do_init(void) {
    AEW_DBG("do_init: start\n");
    android_env_wrapper_register_setups();

    for (struct android_env_wrapper_entry *e = android_env_wrapper_defaults;
         e->name != NULL; e++) {
        if (e->setup != NULL) {
            AEW_DBG("do_init: calling setup for %s\n", e->name);
            e->setup();
        }
    }
    AEW_DBG("do_init: end\n");
}

/* ------------------------------------------------------------------ */
/* Constructor - runs automatically before main()                      */
/* ------------------------------------------------------------------ */

__attribute__((constructor))
static void android_env_wrapper_constructor(void) {
    AEW_DBG("constructor: start\n");

    if (android_env_wrapper_disabled()) {
        AEW_DBG("constructor: disabled via ANDROID_ENV_WRAPPER_DISABLE\n");
        return;
    }

    android_env_wrapper_do_init();

    AEW_DBG("constructor: done\n");
}

void android_env_wrapper_force_link(void) {
    AEW_DBG("force_link: called\n");
    if (!android_env_wrapper_disabled())
        android_env_wrapper_do_init();
}

/*
 * This is an include file for the tmux source code to set default values for the mandatory environment variables if necessary
 *
 *
 * The code in this file sets these environment variables if not already set:
 *
 *   HOME
 *   TERM
 *   TERMINFO
 *   TMUX_TMPDIR
 *   SSL_CERT_FILE (optional)
 *   VIMRUNTIME    (optional, this code is only an example in this file)
 *
 * Intended to be #included from tmux.c (main).
 *
 *  #include "define_missing_environment_variables_for_tmux.c"
 *
 * After including, call:
 *
 *   define_missing_environment_variables_for_tmux();
 *
 * in main().
 */

#ifndef DEFINE_MISSING_ENV_FOR_TMUX_H
#define DEFINE_MISSING_ENV_FOR_TMUX_H

#include <sys/stat.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <errno.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <pwd.h>

/* Set to 1 to enable SSL_CERT_FILE detection. */
#define SET_ENV_VARIABLE_SSL_CERT_FILE 0

static int verbose_enabled(void) {
    const char *v = getenv("VERBOSE");
    return v != NULL && v[0] != '\0';
}

#define VLOG(...) do { \
    if (verbose_enabled()) \
        fprintf(stderr, __VA_ARGS__); \
} while (0)

static int dir_exists(const char *path) {
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

static int file_exists(const char *path) {
    struct stat st;
    return stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

static int env_is_set(const char *name) {
    const char *v = getenv(name);
    return v != NULL && v[0] != '\0';
}


static void setup_home(void) {
    const char *home = getenv("HOME");

    /* Only proceed if HOME is unset, empty, or equals "/". */
    if (home != NULL && home[0] != '\0' && strcmp(home, "/") != 0)
        return;

    char user_home[256];
    user_home[0] = '\0';

    const char *username = NULL;
    struct passwd *pw = getpwuid(getuid());
    if (pw != NULL && pw->pw_name != NULL && pw->pw_name[0] != '\0') {
        username = pw->pw_name;
        snprintf(user_home, sizeof(user_home),
                 "/data/local/tmp/sysroot/home/%s", username);
    }

    const char *tmpdir = getenv("TMUX_TMPDIR");
    const char *candidates[4];
    int n = 0;
    if (user_home[0] != '\0')
        candidates[n++] = user_home;
    candidates[n++] = "/data/local/tmp";
    if (tmpdir != NULL && tmpdir[0] != '\0')
        candidates[n++] = tmpdir;
    candidates[n] = NULL;

    for (int i = 0; candidates[i] != NULL; i++) {
        if (dir_exists(candidates[i])) {
            VLOG("tmux: using HOME=%s\n", candidates[i]);
            setenv("HOME", candidates[i], 1);
            return;
        }
        VLOG("tmux: HOME candidate %s does not exist\n", candidates[i]);
    }

    /* Should not happen since /data/local/tmp usually exists. */
    VLOG("tmux: no suitable HOME directory found\n");
    setenv("HOME", "/data/local/tmp", 1);
}


static void setup_term(void) {
    /* Treat unset and empty string the same: use default. */
    if (env_is_set("TERM"))
        return;
    setenv("TERM", "xterm-256color", 1);
}

static int setup_terminfo(void) {
    /* Treat unset and empty string the same: search for a database. */
    if (env_is_set("TERMINFO"))
        return 0;

    static const char *candidates[] = {
        "/data/local/tmp/usr/share/terminfo",
        "/data/local/tmp/sysroot/etc/terminfo",
        "/system/etc/terminfo",
        "/system_ext/etc/terminfo",
        "/product/etc/terminfo",
        NULL
    };

    for (int i = 0; candidates[i] != NULL; i++) {
        if (dir_exists(candidates[i])) {
            setenv("TERMINFO", candidates[i], 1);
            return 0;
        }
    }
    return 1;
}


/*
 * Check whether a Unix-domain socket can be created and removed
 * inside the given directory. Returns 1 on success, 0 otherwise.
 */
static int can_create_socket(const char *dir) {
    struct sockaddr_un addr;
    char path[sizeof(addr.sun_path)];
    int fd;

    if (snprintf(path, sizeof(path), "%s/.tmux_sock_test_%ld",
                 dir, (long)getpid()) >= (int)sizeof(path)) {
        VLOG("tmux: socket path too long for %s\n", dir);
        return 0;
    }

    fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) {
        VLOG("tmux: socket() in %s failed: %s\n", dir, strerror(errno));
        return 0;
    }

    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, path, sizeof(addr.sun_path) - 1);

    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        VLOG("tmux: bind() in %s failed: %s\n", dir, strerror(errno));
        close(fd);
        return 0;
    }

    close(fd);
    if (unlink(path) != 0)
        VLOG("tmux: unlink() of %s failed: %s\n", path, strerror(errno));
    return 1;
}

static int setup_tmux_tmpdir(void) {
    /* If TMUX_TMPDIR is already set (non-empty), keep it. */
    if (env_is_set("TMUX_TMPDIR")) {
        VLOG("tmux: TMUX_TMPDIR already set to %s\n", getenv("TMUX_TMPDIR"));
        return 0;
    }

    /*
     * If TMPDIR or TMP is set, prefer its value and validate it.
     * Order: TMPDIR, then TMP.
     */
    static const char *tmp_vars[] = { "TMPDIR", "TMP", NULL };
    for (int i = 0; tmp_vars[i] != NULL; i++) {
        const char *val = getenv(tmp_vars[i]);
        if (val == NULL || val[0] == '\0')
            continue;

        if (!dir_exists(val)) {
            VLOG("tmux: %s=%s does not exist or is not a directory\n",
                 tmp_vars[i], val);
            continue;
        }
        if (!can_create_socket(val)) {
            VLOG("tmux: %s=%s unusable (socket test failed)\n",
                 tmp_vars[i], val);
            continue;
        }

        VLOG("tmux: using TMUX_TMPDIR=%s (from %s)\n", val, tmp_vars[i]);
        setenv("TMUX_TMPDIR", val, 1);
        return 0;
    }

    /* Fallback: scan candidate directories. */
    static const char *candidates[] = {
        "/tmp",
        "/data/local/tmp/sysroot/var/tmp",
        "/data/local/tmp",
        NULL
    };

    for (int i = 0; candidates[i] != NULL; i++) {
        if (!dir_exists(candidates[i])) {
            VLOG("tmux: candidate %s does not exist or is not a directory\n",
                 candidates[i]);
            continue;
        }
        if (!can_create_socket(candidates[i])) {
            VLOG("tmux: candidate %s unusable (socket test failed)\n",
                 candidates[i]);
            continue;
        }
        VLOG("tmux: using TMUX_TMPDIR=%s\n", candidates[i]);
        setenv("TMUX_TMPDIR", candidates[i], 1);
        return 0;
    }

    VLOG("tmux: no suitable directory for TMUX_TMPDIR found\n");
    return 1;
}

#if SET_ENV_VARIABLE_SSL_CERT_FILE
static void setup_ssl_cert_file(void) {
    if (getenv("SSL_CERT_FILE") != NULL)
        return;

    static const char *candidates[] = {
        "./ca-certificates.crt",
        "/etc/security/ca-certificates.crt",
        "/data/local/tmp/sysroot/etc/security/ca-certificates.crt",
        NULL
    };

    for (int i = 0; candidates[i] != NULL; i++) {
        if (file_exists(candidates[i])) {
            setenv("SSL_CERT_FILE", candidates[i], 0);
            return;
        }
    }
}
#endif

#if 0  /* optional: VIMRUNTIME detection */
static int setup_vimruntime(void) {
    if (getenv("VIMRUNTIME") != NULL)
        return 0;

    const char *home = getenv("HOME");
    char *home_vim = NULL;

    if (home != NULL) {
        size_t len = strlen(home) + strlen("/vim") + 1;
        home_vim = malloc(len);
        if (home_vim != NULL) {
            snprintf(home_vim, len, "%s/vim", home);
            struct stat st;
            if (stat(home_vim, &st) != 0 || !S_ISDIR(st.st_mode)) {
                free(home_vim);
                home_vim = NULL;
            }
        }
    }

    const char *candidates[8];
    int n = 0;
    candidates[n++] = "./vim";
    if (home_vim != NULL)
        candidates[n++] = home_vim;
    candidates[n++] = "/data/local/tmp/sysroot/usr/share/vim";
    candidates[n++] = "/system/usr/share/vim";
    candidates[n++] = "/system_ext/usr/share/vim";
    candidates[n++] = "/product/usr/share/vim";
    candidates[n] = NULL;

    for (int i = 0; candidates[i] != NULL; i++) {
        if (dir_exists(candidates[i])) {
            setenv("VIMRUNTIME", candidates[i], 0);
            free(home_vim);
            return 0;
        }
    }
    free(home_vim);
    return 1;
}
#endif

static void dump_env_if_verbose(void) {
    if (!verbose_enabled())
        return;

    const char *home     = getenv("HOME");
    const char *term     = getenv("TERM");
    const char *terminfo = getenv("TERMINFO");
    const char *tmpdir   = getenv("TMUX_TMPDIR");

    fprintf(stderr, "HOME=%s\n",        home     ? home     : "(unset)");
    fprintf(stderr, "TERM=%s\n",        term     ? term     : "(unset)");
    fprintf(stderr, "TERMINFO=%s\n",    terminfo ? terminfo : "(unset)");
    fprintf(stderr, "TMUX_TMPDIR=%s\n", tmpdir   ? tmpdir   : "(unset)");
#if SET_ENV_VARIABLE_SSL_CERT_FILE
    {
        const char *ssl = getenv("SSL_CERT_FILE");
        fprintf(stderr, "SSL_CERT_FILE=%s\n", ssl ? ssl : "(unset)");
    }
#endif
}

/*
 * Single entry point. Call this once at the start of main().
 * Returns 0 on success, 1 if TERMINFO could not be determined.
 * Errors are printed to stderr regardless of VERBOSE.
 */
static int
define_missing_environment_variables_for_tmux(void)
{
    setup_tmux_tmpdir();

    setup_home();

#if SET_ENV_VARIABLE_SSL_CERT_FILE
    setup_ssl_cert_file();
#endif

    setup_term();

    if (setup_terminfo() != 0) {
        fprintf(stderr,
            "Error: TERMINFO is not set and no terminfo database was found.\n"
            "Searched in:\n"
            "  /data/local/tmp/usr/share/terminfo\n"
            "  /data/local/tmp/sysroot/etc/terminfo\n"
            "  /system/etc/terminfo\n"
            "  /system_ext/etc/terminfo\n"
            "  /product/etc/terminfo\n"
            "Please set TERMINFO to a valid terminfo directory "
            "or install the database.\n");
        dump_env_if_verbose();
        return 1;
    }

    dump_env_if_verbose();
    return 0;
}

#endif /* DEFINE_MISSING_ENV_FOR_TMUX_H */

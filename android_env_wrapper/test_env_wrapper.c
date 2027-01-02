/*
 * test_env_wrapper.c
 *
 * Test program for android_env_wrapper.c (constructor + setenv version)
 *
 * Usage:
 *   ./test_env_wrapper            -> query all overridden variables
 *   ./test_env_wrapper NAME ...   -> query only the given variables
 *
 * Build:
 *   clang $CFLAGS $LDFLAGS -o test_env_wrapper \
 *       test_env_wrapper.c android_env_wrapper.o
 *
 * The wrapper's constructor runs before main(), so the defaults are
 * already in place when main() starts. This program only reads the
 * values via getenv() and prints them - it does not trigger any
 * initialization itself.
 *
 * Note on VERBOSE:
 *   VLOG output from the wrapper is only visible if VERBOSE was set
 *   in the environment BEFORE the program started, e.g.:
 *       VERBOSE=1 ./test_env_wrapper TERM
 *   Setting VERBOSE inside main() is too late for the constructor.
 * 
 * Credits
 *   This source code was written with the help of https://chat.deepseek.com/
 * 
 * History
 *   02.01.2026 1.0.0
 *     initial version

 */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>

/*
 * Variables that android_env_wrapper.c sets defaults for.
 * Used when no command-line arguments are given.
 */
static const char *overridden_vars[] = {
    "HOME",
    "TERM",
    "TERMINFO",
    "TMUX_TMPDIR",
    "SSL_CERT_FILE",
    "VIMRUNTIME",
    NULL
};

static void print_var(const char *name) {
    char *v = getenv(name);
    printf("%-16s = %s\n", name, v ? v : "(null)");
}

int main(int argc, char **argv) {
    printf("=== android_env_wrapper test (constructor version) ===\n");
    printf("VERBOSE=%s\n",
           getenv("VERBOSE") ? getenv("VERBOSE") : "(unset)");
    printf("ANDROID_ENV_WRAPPER_DISABLE=%s\n",
           getenv("ANDROID_ENV_WRAPPER_DISABLE")
               ? getenv("ANDROID_ENV_WRAPPER_DISABLE")
               : "(unset)");
    printf("\n");

    if (argc > 1) {
        /* Query only the variables given on the command line. */
        for (int i = 1; i < argc; i++) {
            print_var(argv[i]);
        }
    } else {
        /* Query all variables the wrapper sets defaults for. */
        for (int i = 0; overridden_vars[i] != NULL; i++) {
            print_var(overridden_vars[i]);
        }
    }

    return 0;
}

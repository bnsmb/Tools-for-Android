/*
 * test_env_wrapper.c
 *
 * Test program for android_env_wrapper.c
 *
 * Usage:
 *   ./test_env_wrapper            -> query all overridden variables
 *   ./test_env_wrapper NAME ...   -> query only the given variables
 *
 * VERBOSE is set to "1" before any getenv/secure_getenv call so the
 * wrapper's debug output is visible.
 *
 * Build:
 *   gcc -o test_env_wrapper test_env_wrapper.c android_env_wrapper.o
 *
 * Note: The .o must be linked before -lc if you want our getenv to win.
 * With the default gcc invocation above, the .o comes before libc, so
 * it works.
 *
 * Note on secure_getenv:
 *   secure_getenv is a glibc extension (glibc >= 2.17). Android/Bionic
 *   does not provide it. On Android, the test program skips the
 *   secure_getenv check and prints "(not available on this platform)".
 *   The wrapper itself still defines secure_getenv (harmless, never
 *   called on Android), but the test program cannot reference it
 *   because the symbol does not exist in Bionic.
 */

#define _GNU_SOURCE
#define __USE_GNU


#include <stdio.h>
#include <stdlib.h>

#if defined(__GLIBC__)
/* glibc: secure_getenv is declared in <stdlib.h> with _GNU_SOURCE. */
#define HAVE_SECURE_GETENV 1
#else
/* Android/Bionic and others: no secure_getenv. */
#define HAVE_SECURE_GETENV 0
#endif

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
    char *v1 = getenv(name);

    printf("%-16s getenv()        = %s\n",
           name, v1 ? v1 : "(null)");

#if HAVE_SECURE_GETENV
    char *v2 = secure_getenv(name);
    printf("%-16s secure_getenv() = %s\n",
           "",   v2 ? v2 : "(null)");
#else
    printf("%-16s secure_getenv() = (not available on this platform)\n", "");
#endif
}

int main(int argc, char **argv) {
    /*
     * Enable verbose output of the wrapper before any getenv call.
     * Note: setenv() itself may internally call getenv(), but our
     * wrapper's lazy init will run on the first getenv() call anyway.
     */
    setenv("VERBOSE", "1", 1);

    printf("=== android_env_wrapper test ===\n");
    printf("VERBOSE=%s\n", getenv("VERBOSE") ? getenv("VERBOSE") : "(null)");
    printf("ANDROID_ENV_WRAPPER_DISABLE=%s\n",
           getenv("ANDROID_ENV_WRAPPER_DISABLE")
               ? getenv("ANDROID_ENV_WRAPPER_DISABLE")
               : "(unset)");
    printf("\n");

    if (argc > 1) {
        /* Query only the variables given on the command line. */
        for (int i = 1; i < argc; i++) {
            print_var(argv[i]);
            printf("\n");
        }
    } else {
        /* Query all variables the wrapper sets defaults for. */
        for (int i = 0; overridden_vars[i] != NULL; i++) {
            print_var(overridden_vars[i]);
            printf("\n");
        }
    }

    return 0;
}


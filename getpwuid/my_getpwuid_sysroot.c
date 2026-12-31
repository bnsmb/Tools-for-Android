#include <pwd.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <stdio.h>

// Global variables for debug flags (can be reset externally)
static int debug_printed_fallback = 0;
static int debug_printed_home = 0;

/*
 * Function to reset the debug flags (for testing purposes)
 */
void reset_getpwuid_debug_flags(void) {
    debug_printed_fallback = 0;
    debug_printed_home = 0;
}

/*
 * Android-specific implementation of getpwuid
 * - No access to /etc/passwd (does not exist on Android)
 * - Uses $HOME environment variable if set and sensible
 * - Fallback to /data/local/tmp/sysroot/home/shell
 * - Special check: If HOME == "/", fallback is also used
 * - Debug output only if DEBUG environment variable is set
 * - Debug messages are printed only once per process
 * - PID is shown in debug messages
 */
struct passwd *getpwuid(uid_t uid) {
    static struct passwd pwd;
    static char pw_name[64];
    static char pw_passwd[64];
    static char pw_dir[256];
    static char pw_shell[64];
    static char pw_gecos[256];
    
    // Only respond for the current UID
    uid_t current_uid = getuid();
    if (uid != current_uid) {
        return NULL;
    }
    
    // Check whether DEBUG is set
    int debug_mode = (getenv("DEBUG") != NULL);
    
    // Read HOME environment variable
    const char *home_dir = getenv("HOME");
    const char *original_home = home_dir;
    
    // Check whether HOME is set, not empty, and NOT "/"
    if (home_dir == NULL || home_dir[0] == '\0' || strcmp(home_dir, "/") == 0) {
        home_dir = "/data/local/tmp/sysroot/home/shell";
        
        // Debug output only once per process and only if DEBUG is set
        if (debug_mode && !debug_printed_fallback) {
            fprintf(stderr, "getpwuid[%d]: HOME=%s -> using fallback: %s\n", 
                    getpid(), 
                    original_home ? original_home : "(NULL)", 
                    home_dir);
            debug_printed_fallback = 1;
        }
    } else {
        // Debug output only once per process and only if DEBUG is set
        if (debug_mode && !debug_printed_home) {
            fprintf(stderr, "getpwuid[%d]: using HOME=%s\n", 
                    getpid(), home_dir);
            debug_printed_home = 1;
        }
    }
    
    // Fill structure with Android-typical values
    snprintf(pw_name, sizeof(pw_name), "shell");
    snprintf(pw_passwd, sizeof(pw_passwd), "x");
    snprintf(pw_dir, sizeof(pw_dir), "%s", home_dir);
    snprintf(pw_shell, sizeof(pw_shell), "/system/bin/sh");
    snprintf(pw_gecos, sizeof(pw_gecos), "Android Shell User");
    
    pwd.pw_name = pw_name;
    pwd.pw_passwd = pw_passwd;
    pwd.pw_uid = uid;
    pwd.pw_gid = uid;  // Android often uses the same UID/GID
    pwd.pw_dir = pw_dir;
    pwd.pw_shell = pw_shell;
    pwd.pw_gecos = pw_gecos;
    
    return &pwd;
}


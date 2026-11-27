/*
 * load_policy.c - Load an SELinux policy into the kernel.
 *
 * Build:  clang -O2 -o load_policy load_policy.c
 * Usage:  ./load_policy [OPTION]... [POLICY_FILE]
 *         Default policy file: /sys/fs/selinux/policy
 *
 * Requires root (CAP_MAC_ADMIN) to write the policy blob.
 */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>

#define PROGRAM_NAME        "load_policy"
#define PROGRAM_VERSION     "1.0.0"

#define DEFAULT_POLICY_PATH "/sys/fs/selinux/policy"
#define LOAD_PATH           "/sys/fs/selinux/load"

/* Print usage information to the given stream. */
static void usage(FILE *out, const char *prog)
{
    fprintf(out,
        "Usage: %s [OPTION]... [POLICY_FILE]\n"
        "\n"
        "Load an SELinux policy file into the running kernel.\n"
        "\n"
        "Arguments:\n"
        "  POLICY_FILE          Path to the binary policy to load.\n"
        "                       Default: %s\n"
        "\n"
        "Options:\n"
        "  -h, --help           Show this help and exit.\n"
        "  -V, --version        Show version information and exit.\n"
        "\n"
        "The policy is written to %s and requires\n"
        "CAP_MAC_ADMIN (typically root).\n",
        prog, DEFAULT_POLICY_PATH, LOAD_PATH);
}

/* Print version information to stdout. */
static void version(void)
{
    printf("%s %s\n", PROGRAM_NAME, PROGRAM_VERSION);
}

/* Read the entire file into a malloc'ed buffer. */
static unsigned char *read_file(const char *path, size_t *out_len)
{
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        fprintf(stderr, "open(%s): %s\n", path, strerror(errno));
        return NULL;
    }

    struct stat st;
    if (fstat(fd, &st) < 0) {
        fprintf(stderr, "fstat(%s): %s\n", path, strerror(errno));
        close(fd);
        return NULL;
    }

    size_t cap = (st.st_size > 0) ? (size_t)st.st_size : 65536;
    size_t len = 0;
    unsigned char *buf = malloc(cap);
    if (!buf) {
        fprintf(stderr, "malloc: %s\n", strerror(errno));
        close(fd);
        return NULL;
    }

    for (;;) {
        if (len == cap) {
            size_t newcap = cap * 2;
            unsigned char *nbuf = realloc(buf, newcap);
            if (!nbuf) {
                fprintf(stderr, "realloc: %s\n", strerror(errno));
                free(buf);
                close(fd);
                return NULL;
            }
            buf = nbuf;
            cap = newcap;
        }
        ssize_t n = read(fd, buf + len, cap - len);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            fprintf(stderr, "read(%s): %s\n", path, strerror(errno));
            free(buf);
            close(fd);
            return NULL;
        }
        if (n == 0)
            break;
        len += (size_t)n;
    }

    close(fd);
    *out_len = len;
    return buf;
}

/* Write the entire buffer to /sys/fs/selinux/load. */
static int write_policy(const unsigned char *buf, size_t len)
{
    int fd = open(LOAD_PATH, O_WRONLY | O_CLOEXEC);
    if (fd < 0) {
        fprintf(stderr, "open(%s): %s\n", LOAD_PATH, strerror(errno));
        return -1;
    }

    size_t written = 0;
    while (written < len) {
        ssize_t n = write(fd, buf + written, len - written);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            fprintf(stderr, "write(%s): %s\n", LOAD_PATH, strerror(errno));
            close(fd);
            return -1;
        }
        written += (size_t)n;
    }

    if (close(fd) < 0) {
        fprintf(stderr, "close(%s): %s\n", LOAD_PATH, strerror(errno));
        return -1;
    }
    return 0;
}

int main(int argc, char **argv)
{
    const char *path = DEFAULT_POLICY_PATH;
    int have_path = 0;

    /* Parse options and arguments. Stop option parsing at first non-option. */
    for (int i = 1; i < argc; i++) {
        const char *arg = argv[i];

        if (strcmp(arg, "-h") == 0 || strcmp(arg, "--help") == 0) {
            usage(stdout, argv[0]);
            return 0;
        }
        if (strcmp(arg, "-V") == 0 || strcmp(arg, "--version") == 0) {
            version();
            return 0;
        }
        if (strcmp(arg, "--") == 0) {
            /* End of options; remaining args are positional. */
            i++;
            if (i < argc) {
                if (have_path) {
                    fprintf(stderr, "%s: too many arguments\n", argv[0]);
                    usage(stderr, argv[0]);
                    return 2;
                }
                path = argv[i];
                have_path = 1;
            }
            break;
        }
        if (arg[0] == '-' && arg[1] != '\0') {
            fprintf(stderr, "%s: unknown option '%s'\n", argv[0], arg);
            usage(stderr, argv[0]);
            return 2;
        }

        if (have_path) {
            fprintf(stderr, "%s: too many arguments\n", argv[0]);
            usage(stderr, argv[0]);
            return 2;
        }
        path = arg;
        have_path = 1;
    }

    size_t len = 0;
    unsigned char *buf = read_file(path, &len);
    if (!buf)
        return 1;

    if (len == 0) {
        fprintf(stderr, "policy file %s is empty\n", path);
        free(buf);
        return 1;
    }

    int rc = write_policy(buf, len);
    free(buf);

    if (rc != 0)
        return 1;

    fprintf(stderr, "loaded policy from %s (%zu bytes)\n", path, len);
    return 0;
}

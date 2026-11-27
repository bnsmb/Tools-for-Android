#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#define MAX_LINE 8192
#define MAX_PERMS 64
#define MAX_PERM_LEN 32
#define MAX_RULES 8192

#define PROG_VERSION "1.2.0"
#define DEFAULT_POLICY "/data/local/tmp/policy"
#define DEFAULT_OUTPUT "/data/local/tmp/policy"

static const char *g_policy_path = DEFAULT_POLICY;
static const char *g_output_path = DEFAULT_OUTPUT;

struct rule {
    char scontext[256];
    char tcontext[256];
    char tclass[256];
    char perms[1024];
};

static struct rule g_seen[MAX_RULES];
static int g_seen_count = 0;

static int extract_context(const char *line, const char *key, char *out, size_t out_size) {
    const char *start = strstr(line, key);
    if (!start) return 0;
    start += strlen(key);

    const char *p = start;
    int colon_count = 0;
    while (*p && colon_count < 2) {
        if (*p == ':') colon_count++;
        p++;
    }
    if (colon_count < 2) return 0;

    const char *type_start = p;
    const char *type_end = strchr(type_start, ':');
    if (!type_end) type_end = type_start + strlen(type_start);

    size_t len = type_end - type_start;
    if (len >= out_size) len = out_size - 1;
    strncpy(out, type_start, len);
    out[len] = '\0';
    return 1;
}

static int extract_perms(const char *line, char perms[][MAX_PERM_LEN], int max_perms) {
    const char *denied = strstr(line, "denied");
    if (!denied) return 0;

    const char *brace = strchr(denied, '{');
    if (!brace) return 0;
    brace++;

    const char *end = strchr(brace, '}');
    if (!end) return 0;

    int count = 0;
    char buf[1024];
    size_t len = end - brace;
    if (len >= sizeof(buf)) len = sizeof(buf) - 1;
    strncpy(buf, brace, len);
    buf[len] = '\0';

    char *token = strtok(buf, " \t\n\r");
    while (token && count < max_perms) {
        strncpy(perms[count], token, MAX_PERM_LEN - 1);
        perms[count][MAX_PERM_LEN - 1] = '\0';
        count++;
        token = strtok(NULL, " \t\n\r");
    }
    return count;
}

static int extract_tclass(const char *line, char *out, size_t out_size) {
    const char *start = strstr(line, "tclass=");
    if (!start) return 0;
    start += 7;

    const char *end = start;
    while (*end && !isspace((unsigned char)*end)) end++;

    size_t len = end - start;
    if (len >= out_size) len = out_size - 1;
    strncpy(out, start, len);
    out[len] = '\0';
    return 1;
}

static int perm_cmp(const void *a, const void *b) {
    return strcmp((const char *)a, (const char *)b);
}

static void normalize_perms(char perms[][MAX_PERM_LEN], int *perm_count,
                            char *out, size_t out_size) {
    qsort(perms, *perm_count, MAX_PERM_LEN, perm_cmp);

    out[0] = '\0';
    size_t used = 0;
    int kept = 0;
    for (int i = 0; i < *perm_count; i++) {
        if (i > 0 && strcmp(perms[i], perms[i - 1]) == 0)
            continue;
        int n = snprintf(out + used, out_size - used, "%s%s",
                         kept ? " " : "", perms[i]);
        if (n < 0 || (size_t)n >= out_size - used)
            break;
        used += n;
        kept++;
    }
    *perm_count = kept;
}

static int rule_is_new(const char *scontext, const char *tcontext,
                       const char *tclass, const char *perms) {
    for (int i = 0; i < g_seen_count; i++) {
        if (strcmp(g_seen[i].scontext, scontext) == 0 &&
            strcmp(g_seen[i].tcontext, tcontext) == 0 &&
            strcmp(g_seen[i].tclass,   tclass)   == 0 &&
            strcmp(g_seen[i].perms,    perms)    == 0) {
            return 0;
        }
    }
    if (g_seen_count >= MAX_RULES)
        return 0;
    strncpy(g_seen[g_seen_count].scontext, scontext, sizeof(g_seen[0].scontext) - 1);
    strncpy(g_seen[g_seen_count].tcontext, tcontext, sizeof(g_seen[0].tcontext) - 1);
    strncpy(g_seen[g_seen_count].tclass,   tclass,   sizeof(g_seen[0].tclass) - 1);
    strncpy(g_seen[g_seen_count].perms,    perms,    sizeof(g_seen[0].perms) - 1);
    g_seen_count++;
    return 1;
}

static void print_command(const char *scontext, const char *tcontext, const char *tclass,
                          const char *perms, int format) {
    if (format == 1) {
        char comma_perms[1024];
        size_t j = 0;
        for (size_t i = 0; perms[i] && j < sizeof(comma_perms) - 1; i++) {
            comma_perms[j++] = (perms[i] == ' ') ? ',' : perms[i];
        }
        comma_perms[j] = '\0';
        printf("sepolicy-inject -s %s -t %s -c %s -p %s -P %s -o %s\n",
               scontext, tcontext, tclass, comma_perms,
               g_policy_path, g_output_path);
    } else if (format == 2) {
        printf("/product/bin/magiskpolicy --live 'allow %s %s %s { %s }'\n",
               scontext, tcontext, tclass, perms);
    } else {
        printf("allow %s %s:%s { %s };\n",
               scontext, tcontext, tclass, perms);
    }
}

static void print_help(const char *prog) {
    printf("Usage: %s [OPTIONS] [-i <inputfile>]\n", prog);
    printf("Version: %s\n\n", PROG_VERSION);
    printf("Options:\n");
    printf("      --sepolicy-inject    Emit sepolicy-inject commands\n");
    printf("  -S, --sepolicy-script    Emit sepolicy-inject commands wrapped in a\n");
    printf("                           copy / inject / copy-back / load_policy script\n");
    printf("      --magisk             Emit magiskpolicy --live commands\n");
    printf("  -i, --input FILE         Read AVC denials from FILE instead of stdin\n");
    printf("  -P, --policy PATH        Policy file for sepolicy-inject [default: %s]\n", DEFAULT_POLICY);
    printf("  -o, --output PATH        Output file for sepolicy-inject [default: %s]\n", DEFAULT_OUTPUT);
    printf("  -V, --version            Print version and exit\n");
    printf("  -h, --help               Show this help\n\n");
    printf("Default input: stdin\n");
    printf("Only lines containing both \"avc:\" and \"denied\" are processed.\n");
    printf("Duplicate rules are printed only once (permissions are normalized).\n");
}

int main(int argc, char *argv[]) {
    int format = 0;
    int script_mode = 0;
    const char *input_file = NULL;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--sepolicy-inject") == 0) {
            format = 1;
        } else if (strcmp(argv[i], "-S") == 0 || strcmp(argv[i], "--sepolicy-script") == 0) {
            format = 1;
            script_mode = 1;
        } else if (strcmp(argv[i], "--magisk") == 0) {
            format = 2;
        } else if ((strcmp(argv[i], "-i") == 0 || strcmp(argv[i], "--input") == 0) && i + 1 < argc) {
            input_file = argv[++i];
        } else if ((strcmp(argv[i], "-P") == 0 || strcmp(argv[i], "--policy") == 0) && i + 1 < argc) {
            g_policy_path = argv[++i];
        } else if ((strcmp(argv[i], "-o") == 0 || strcmp(argv[i], "--output") == 0) && i + 1 < argc) {
            g_output_path = argv[++i];
        } else if (strcmp(argv[i], "-V") == 0 || strcmp(argv[i], "--version") == 0) {
            printf("%s %s\n", argv[0], PROG_VERSION);
            return 0;
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            print_help(argv[0]);
            return 0;
        } else {
            fprintf(stderr, "Unknown option: %s\n", argv[i]);
            fprintf(stderr, "Try '%s --help' for more information.\n", argv[0]);
            return 2;
        }
    }

    FILE *fp = stdin;
    if (input_file) {
        fp = fopen(input_file, "r");
        if (!fp) {
            perror("Cannot open input file");
            return 1;
        }
    }

    if (script_mode) {
        printf("cp /sys/fs/selinux/policy %s\n", g_policy_path);
    }

    char line[MAX_LINE];
    while (fgets(line, sizeof(line), fp)) {
        if (!strstr(line, "avc:") || !strstr(line, "denied"))
            continue;

        char scontext[256] = {0};
        char tcontext[256] = {0};
        char tclass[256]   = {0};
        char perms[MAX_PERMS][MAX_PERM_LEN];
        int perm_count = 0;

        if (!extract_context(line, "scontext=", scontext, sizeof(scontext))) continue;
        if (!extract_context(line, "tcontext=", tcontext, sizeof(tcontext))) continue;
        if (!extract_tclass(line, tclass, sizeof(tclass))) continue;

        perm_count = extract_perms(line, perms, MAX_PERMS);
        if (perm_count == 0) continue;

        char norm_perms[1024];
        normalize_perms(perms, &perm_count, norm_perms, sizeof(norm_perms));
        if (perm_count == 0) continue;

        if (!rule_is_new(scontext, tcontext, tclass, norm_perms))
            continue;

        print_command(scontext, tcontext, tclass, norm_perms, format);
    }

    if (script_mode) {
        printf("cp %s /sys/fs/selinux/policy\n", g_output_path );
        printf("load_policy /sys/fs/selinux/policy\n");
    }

    if (fp != stdin) fclose(fp);
    return 0;
}


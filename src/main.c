#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "views.h"

/* ============================================================
   sim16: command-line front end for the emulator
   ============================================================ */

static void usage(FILE *f, const char *argv0) {
    fprintf(f,
        "Usage:\n"
        "  %s isa                       print the instruction set with binary codes\n"
        "  %s run    <program> [opts]   run to HALT and print the final state\n"
        "  %s step   <program> [opts]   show every clock tick and the CPU and RAM\n"
        "                                 after every instruction\n"
        "  %s debug  <program> [opts]   same as step, pausing after each instruction\n"
        "  %s layout <program> [opts]   four program segments at load, at every CALL,\n"
        "                                 and at the end\n"
        "\n"
        "<program> is a .bin file from sim16asm or a hand-written .mc file.\n"
        "\n"
        "Options:\n"
        "  --ram ADDR:LEN           RAM window to show (repeatable; default 0x0000:16)\n"
        "  --name ADDR=LABEL        label a data word, e.g. --name 0x0004=sum (repeatable)\n"
        "  --ticks                  step: print the full CPU state after every clock tick\n"
        "  --call NAME              layout: name of the called function, e.g. multiply\n"
        "  --args N                 layout: the function takes N arguments in R0..R3\n"
        "                           (default 1)\n"
        "  --max-instructions N     stop with a fault after N instructions (default %u,\n"
        "                           0 = no limit)\n",
        argv0, argv0, argv0, argv0, argv0, CPU_DEFAULT_MAX_INSTRUCTIONS);
}

static int parse_u16(const char *s, uint16_t *out) {
    char *end;
    errno = 0;
    unsigned long v = strtoul(s, &end, 0);
    if (end == s || *end || errno || v > 0xFFFF) return 0;
    *out = (uint16_t)v;
    return 1;
}

static int parse_window(const char *s, RamWindow *w) {
    char buf[32];
    const char *colon = strchr(s, ':');
    if (!colon || (size_t)(colon - s) >= sizeof(buf)) return 0;
    memcpy(buf, s, (size_t)(colon - s));
    buf[colon - s] = '\0';
    uint16_t base, len;
    if (!parse_u16(buf, &base) || !parse_u16(colon + 1, &len) || len == 0) return 0;
    if ((uint32_t)base + len > 0x10000u) return 0;
    w->base = base;
    w->length = len;
    return 1;
}

static int parse_name(const char *s, RamName *n) {
    char buf[32];
    const char *eq = strchr(s, '=');
    if (!eq || (size_t)(eq - s) >= sizeof(buf) || !eq[1]) return 0;
    memcpy(buf, s, (size_t)(eq - s));
    buf[eq - s] = '\0';
    if (!parse_u16(buf, &n->addr)) return 0;
    snprintf(n->label, sizeof(n->label), "%s", eq + 1);
    return 1;
}

int main(int argc, char *argv[]) {
    if (argc >= 2 && strcmp(argv[1], "isa") == 0) {
        view_isa(stdout);
        return 0;
    }
    if (argc >= 2 && (strcmp(argv[1], "-h") == 0 || strcmp(argv[1], "--help") == 0)) {
        usage(stdout, argv[0]);
        return 0;
    }
    if (argc < 3) {
        usage(stderr, argv[0]);
        return 2;
    }

    const char *cmd = argv[1];
    ViewOptions opt;
    memset(&opt, 0, sizeof(opt));
    opt.path = argv[2];
    opt.max_instructions = CPU_DEFAULT_MAX_INSTRUCTIONS;
    opt.call_args = 1;

    for (int i = 3; i < argc; i++) {
        const char *a = argv[i];
        const char *value = i + 1 < argc ? argv[i + 1] : NULL;
        if (strcmp(a, "--ticks") == 0) {
            opt.every_tick = 1;
        } else if (strcmp(a, "--ram") == 0 && value) {
            if (opt.window_count >= MAX_RAM_WINDOWS ||
                !parse_window(value, &opt.windows[opt.window_count])) {
                fprintf(stderr, "sim16: bad --ram '%s' (expected ADDR:LEN, e.g. 0x0000:6)\n", value);
                return 2;
            }
            opt.window_count++;
            i++;
        } else if (strcmp(a, "--name") == 0 && value) {
            if (opt.name_count >= MAX_RAM_NAMES ||
                !parse_name(value, &opt.names[opt.name_count])) {
                fprintf(stderr, "sim16: bad --name '%s' (expected ADDR=LABEL)\n", value);
                return 2;
            }
            opt.name_count++;
            i++;
        } else if (strcmp(a, "--call") == 0 && value) {
            opt.call_name = value;
            i++;
        } else if (strcmp(a, "--args") == 0 && value) {
            if (strlen(value) != 1 || value[0] < '0' || value[0] > '4') {
                fprintf(stderr, "sim16: bad --args '%s' (expected 0 to 4)\n", value);
                return 2;
            }
            opt.call_args = value[0] - '0';
            i++;
        } else if (strcmp(a, "--max-instructions") == 0 && value) {
            char *end;
            errno = 0;
            unsigned long long n = strtoull(value, &end, 10);
            if (end == value || *end || errno) {
                fprintf(stderr, "sim16: bad --max-instructions '%s'\n", value);
                return 2;
            }
            opt.max_instructions = n;
            i++;
        } else {
            fprintf(stderr, "sim16: unknown or incomplete option '%s'\n\n", a);
            usage(stderr, argv[0]);
            return 2;
        }
    }

    if (strcmp(cmd, "run") == 0)    return view_run(&opt);
    if (strcmp(cmd, "step") == 0)   return view_step(&opt);
    if (strcmp(cmd, "debug") == 0)  { opt.interactive = 1; return view_step(&opt); }
    if (strcmp(cmd, "layout") == 0) return view_layout(&opt);

    fprintf(stderr, "sim16: unknown command '%s'\n\n", cmd);
    usage(stderr, argv[0]);
    return 2;
}

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "loader.h"

static int hex_value(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    c = (char)toupper((unsigned char)c);
    return (c >= 'A' && c <= 'F') ? c - 'A' + 10 : -1;
}

/* Parse one line's word. Returns 1 for a word, 0 for blank, -1 on error. */
static int parse_word(const char *line, uint16_t *word) {
    char digits[64];
    int n = 0;
    for (const char *p = line; *p && *p != ';'; p++) {
        if (isspace((unsigned char)*p) || *p == '_') continue;
        if (n >= (int)sizeof(digits) - 1) return -1;
        digits[n++] = *p;
    }
    digits[n] = '\0';
    if (n == 0) return 0;

    const char *d = digits;
    if (n == 16 && strspn(d, "01") == 16) {          /* binary */
        uint16_t w = 0;
        for (int i = 0; i < 16; i++) w = (uint16_t)((w << 1) | (d[i] - '0'));
        *word = w;
        return 1;
    }
    if (d[0] == '0' && (d[1] == 'x' || d[1] == 'X')) { d += 2; n -= 2; }
    if (n == 4) {                                     /* hex */
        uint16_t w = 0;
        for (int i = 0; i < 4; i++) {
            int v = hex_value(d[i]);
            if (v < 0) return -1;
            w = (uint16_t)((w << 4) | v);
        }
        *word = w;
        return 1;
    }
    return -1;
}

int loader_parse_mc(const char *text, uint8_t *out, uint32_t capacity,
                    uint32_t *out_size, char *err, size_t err_size) {
    uint32_t size = 0;
    int line_num = 0;
    while (*text) {
        const char *end = strchr(text, '\n');
        size_t len = end ? (size_t)(end - text) : strlen(text);
        char line[256];
        line_num++;
        if (len >= sizeof(line)) {
            snprintf(err, err_size, "line %d: line is too long", line_num);
            return -1;
        }
        memcpy(line, text, len);
        line[len] = '\0';
        text += len + (end ? 1 : 0);

        uint16_t word;
        int rc = parse_word(line, &word);
        if (rc < 0) {
            snprintf(err, err_size,
                     "line %d: expected 16 binary digits or 4 hex digits, found \"%s\"",
                     line_num, line);
            return -1;
        }
        if (rc == 0) continue;
        if (size + 2 > capacity) {
            snprintf(err, err_size, "line %d: program does not fit in the Code segment", line_num);
            return -1;
        }
        out[size++] = (uint8_t)(word & 0xFF);         /* little endian */
        out[size++] = (uint8_t)(word >> 8);
    }
    if (size == 0) {
        snprintf(err, err_size, "no machine-code words found");
        return -1;
    }
    *out_size = size;
    return 0;
}

static int ends_with(const char *s, const char *suffix) {
    size_t a = strlen(s), b = strlen(suffix);
    return a >= b && strcmp(s + a - b, suffix) == 0;
}

int loader_load_file(const char *path, uint8_t *out, uint32_t capacity,
                     uint32_t *out_size, char *err, size_t err_size) {
    FILE *f = fopen(path, "rb");
    if (!f) {
        snprintf(err, err_size, "cannot open '%s'", path);
        return -1;
    }
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); snprintf(err, err_size, "cannot read '%s'", path); return -1; }
    long size = ftell(f);
    rewind(f);
    long limit = ends_with(path, ".mc") ? 1024L * 1024L : (long)capacity;
    if (size <= 0 || size > limit) {
        fclose(f);
        snprintf(err, err_size, "'%s' is empty or larger than the Code segment", path);
        return -1;
    }
    char *buf = malloc((size_t)size + 1);
    if (!buf) { fclose(f); snprintf(err, err_size, "out of memory"); return -1; }
    size_t got = fread(buf, 1, (size_t)size, f);
    fclose(f);
    if (got != (size_t)size) {
        free(buf);
        snprintf(err, err_size, "cannot read '%s'", path);
        return -1;
    }

    int rc = 0;
    if (ends_with(path, ".mc")) {
        buf[got] = '\0';
        char inner[200];
        rc = loader_parse_mc(buf, out, capacity, out_size, inner, sizeof(inner));
        if (rc) snprintf(err, err_size, "%s: %s", path, inner);
    } else {
        memcpy(out, buf, got);
        *out_size = (uint32_t)got;
    }
    free(buf);
    return rc;
}

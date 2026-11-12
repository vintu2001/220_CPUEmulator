#include <ctype.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "assembler.h"

/* ============================================================
   Lexer: turns one source line into a label, a .string
   directive, or a list of classified tokens.
   ============================================================ */

void asm_error(AsmContext *ctx, int line_num, const char *fmt, ...) {
    va_list args;
    FILE *out = ctx && ctx->error_stream ? ctx->error_stream : stderr;
    fprintf(out, "%s:%d: error: ",
            ctx && ctx->source_name ? ctx->source_name : "<input>", line_num);
    va_start(args, fmt);
    vfprintf(out, fmt, args);
    va_end(args);
    fputc('\n', out);
    if (ctx) ctx->errors++;
}

const char *lex_error_message(int code) {
    switch (code) {
        case LEX_ERR_LABEL:        return "label must be letters, digits, or '_' and not start with a digit";
        case LEX_ERR_UNTERMINATED: return "string is missing its closing quote";
        case LEX_ERR_STRING:       return ".string needs one quoted string and nothing after it";
        case LEX_ERR_DIRECTIVE:    return "unknown directive (only .string is supported)";
        case LEX_ERR_TOKENS:       return "too many operands on one line";
        default:                   return "syntax error";
    }
}

static void str_toupper(char *s) {
    for (; *s; s++) *s = (char)toupper((unsigned char)*s);
}

static char *str_trim(char *s) {
    while (isspace((unsigned char)*s)) s++;
    size_t n = strlen(s);
    while (n > 0 && isspace((unsigned char)s[n - 1])) s[--n] = '\0';
    return s;
}

static int is_identifier(const char *s, size_t len) {
    if (len == 0 || isdigit((unsigned char)s[0])) return 0;
    for (size_t i = 0; i < len; i++)
        if (!isalnum((unsigned char)s[i]) && s[i] != '_') return 0;
    return 1;
}

/* Parse decimal, 0x hex, or 0b binary, with an optional '-' */
static int parse_number(const char *text, long *out) {
    const char *p = text;
    int negative = 0, base = 10;
    if (*p == '-') { negative = 1; p++; }
    if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) { base = 16; p += 2; }
    else if (p[0] == '0' && (p[1] == 'b' || p[1] == 'B')) { base = 2; p += 2; }
    if (!*p || *p == '-' || *p == '+') return 0;
    char *end;
    errno = 0;
    long value = strtol(p, &end, base);
    if (*end != '\0' || errno == ERANGE) return 0;
    *out = negative ? -value : value;
    return 1;
}

int parse_register(const char *text, uint8_t *out_reg) {
    if (!text || strlen(text) != 2) return 0;
    if (toupper((unsigned char)text[0]) != 'R') return 0;
    if (text[1] < '0' || text[1] > '3') return 0;
    *out_reg = (uint8_t)(text[1] - '0');
    return 1;
}

int parse_immediate(const char *text, int32_t *out_val) {
    long value;
    if (!text || text[0] != '#' || !parse_number(text + 1, &value)) return 0;
    if (value < -32768 || value > 65535) return 0;
    *out_val = (int32_t)value;
    return 1;
}

int parse_mnemonic(const char *text, Opcode *out_op, int *out_operands) {
    const IsaEntry *e = isa_find(text);
    if (!e) return 0;
    if (out_op) *out_op = e->opcode;
    if (out_operands) {
        switch (e->format) {
            case FMT_NONE:              *out_operands = 0; break;
            case FMT_REG: case FMT_TARGET: *out_operands = 1; break;
            default:                    *out_operands = 2; break;
        }
    }
    return 1;
}

static Token lex_token(const char *raw) {
    Token tok;
    memset(&tok, 0, sizeof(tok));
    strncpy(tok.text, raw, MAX_TOKEN_LEN - 1);
    size_t len = strlen(raw);
    long value;

    if (parse_register(raw, &tok.reg_val)) {
        tok.type = TOK_REGISTER;
    } else if (raw[0] == '#') {
        tok.type = parse_immediate(raw, &tok.int_val) ? TOK_IMMEDIATE : TOK_UNKNOWN;
    } else if (raw[0] == '[' && len >= 2 && raw[len - 1] == ']') {
        char inner[MAX_TOKEN_LEN];
        memcpy(inner, raw + 1, len - 2);
        inner[len - 2] = '\0';
        char *s = str_trim(inner);
        if (parse_register(s, &tok.reg_val)) {
            tok.type = TOK_ADDR_INDIR;
        } else if (parse_number(s, &value) && value >= 0 && value <= 0xFFFF) {
            tok.type     = TOK_ADDR_DIRECT;
            tok.addr_val = (uint16_t)value;
        } else {
            tok.type = TOK_UNKNOWN;
        }
    } else if (isdigit((unsigned char)raw[0])) {
        if (parse_number(raw, &value) && value >= 0 && value <= 0xFFFF) {
            tok.type     = TOK_NUMBER;
            tok.int_val  = (int32_t)value;
            tok.addr_val = (uint16_t)value;
        } else {
            tok.type = TOK_UNKNOWN;
        }
    } else if (isa_find(raw)) {
        tok.type = TOK_MNEMONIC;
    } else if (is_identifier(raw, len)) {
        tok.type = TOK_LABEL_REF;
    } else {
        tok.type = TOK_UNKNOWN;
    }
    return tok;
}

/* Cut the line at the first ';' outside double quotes.
   Returns 0, or LEX_ERR_UNTERMINATED for an unclosed quote. */
static int strip_comment(char *s) {
    int in_quote = 0;
    for (char *p = s; *p; p++) {
        if (in_quote && *p == '\\' && p[1]) { p++; continue; }
        if (*p == '"') in_quote = !in_quote;
        else if (*p == ';' && !in_quote) { *p = '\0'; break; }
    }
    return in_quote ? LEX_ERR_UNTERMINATED : 0;
}

/* Parse `"text"` with escapes into out->string_data. */
static int lex_string_directive(const char *s, ParsedLine *out) {
    while (isspace((unsigned char)*s)) s++;
    if (*s != '"') return LEX_ERR_STRING;
    s++;
    int n = 0;
    while (*s && *s != '"') {
        char c = *s++;
        if (c == '\\') {
            switch (*s++) {
                case 'n':  c = '\n'; break;
                case 't':  c = '\t'; break;
                case '0':  c = '\0'; break;
                case '\\': c = '\\'; break;
                case '"':  c = '"';  break;
                default:   return LEX_ERR_STRING;
            }
        }
        if (n >= MAX_LINE_LEN - 1) return LEX_ERR_STRING;
        out->string_data[n++] = c;
    }
    if (*s != '"') return LEX_ERR_UNTERMINATED;
    s++;
    while (isspace((unsigned char)*s)) s++;
    if (*s) return LEX_ERR_STRING;
    out->string_data[n]     = '\0';
    out->string_len         = n;
    out->is_string_directive = 1;
    return 0;
}

int lex_line(const char *line, int line_num, ParsedLine *out) {
    memset(out, 0, sizeof(*out));
    out->line_num = line_num;

    char buf[MAX_LINE_LEN];
    strncpy(buf, line, MAX_LINE_LEN - 1);
    buf[MAX_LINE_LEN - 1] = '\0';

    int rc = strip_comment(buf);
    if (rc) return rc;
    char *s = str_trim(buf);
    if (!*s) return 0;

    /* Label: an identifier followed by ':' before any space or quote */
    size_t word_len = strcspn(s, " \t\"");
    char *colon = memchr(s, ':', word_len);
    if (colon) {
        size_t label_len = (size_t)(colon - s);
        if (!is_identifier(s, label_len) || label_len >= MAX_LABEL_LEN)
            return LEX_ERR_LABEL;
        memcpy(out->label, s, label_len);
        out->label[label_len] = '\0';
        str_toupper(out->label);
        out->has_label = 1;
        s = str_trim(colon + 1);
        if (!*s) return 0;
    }

    /* Directive */
    if (s[0] == '.') {
        size_t n = strcspn(s, " \t");
        char name[8] = "";
        if (n == 7) {
            memcpy(name, s, 7);
            name[7] = '\0';
            str_toupper(name);
        }
        if (strcmp(name, ".STRING") == 0)
            return lex_string_directive(s + 7, out);
        return LEX_ERR_DIRECTIVE;
    }

    /* Instruction tokens, separated by spaces, tabs, or commas */
    char *p = s;
    int count = 0;
    while (*p) {
        while (*p == ' ' || *p == '\t' || *p == ',') p++;
        if (!*p) break;
        if (count >= MAX_TOKENS) return LEX_ERR_TOKENS;

        char word[MAX_TOKEN_LEN];
        int  n = 0;
        if (*p == '[') {
            while (*p && *p != ']' && n < MAX_TOKEN_LEN - 2) word[n++] = *p++;
            if (*p == ']') word[n++] = *p++;
        } else {
            while (*p && *p != ' ' && *p != '\t' && *p != ',' && n < MAX_TOKEN_LEN - 1)
                word[n++] = *p++;
        }
        word[n] = '\0';
        if (word[0] != '#' && word[0] != '[') str_toupper(word);
        out->tokens[count++] = lex_token(word);
    }
    out->token_count = count;
    return count;
}

int lex_source(AsmContext *ctx, const char *text) {
    int line_num = 0;
    ctx->line_count = 0;

    while (*text) {
        const char *end = strchr(text, '\n');
        size_t len = end ? (size_t)(end - text) : strlen(text);
        line_num++;
        if (len >= MAX_LINE_LEN) {
            asm_error(ctx, line_num, "line is longer than %d characters", MAX_LINE_LEN - 1);
            return -1;
        }
        char line[MAX_LINE_LEN];
        memcpy(line, text, len);
        line[len] = '\0';
        if (len && line[len - 1] == '\r') line[len - 1] = '\0';
        text += len + (end ? 1 : 0);

        if (ctx->line_count >= MAX_LINES) {
            asm_error(ctx, line_num, "source has more than %d statements", MAX_LINES);
            return -1;
        }
        ParsedLine *pl = &ctx->lines[ctx->line_count];
        int rc = lex_line(line, line_num, pl);
        if (rc < 0) {
            asm_error(ctx, line_num, "%s", lex_error_message(rc));
            continue;
        }
        if (pl->has_label || pl->is_string_directive || rc > 0) {
            char *trimmed = str_trim(line);
            strncpy(pl->raw_text, trimmed, MAX_LINE_LEN - 1);
            ctx->line_count++;
        }
    }
    return ctx->errors ? -1 : ctx->line_count;
}

int lex_file(AsmContext *ctx, const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "error: cannot open '%s'\n", path);
        return -1;
    }
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return -1; }
    long size = ftell(f);
    rewind(f);
    if (size < 0 || size > 1024 * 1024) {
        fprintf(stderr, "error: '%s' is too large\n", path);
        fclose(f);
        return -1;
    }
    char *text = malloc((size_t)size + 1);
    if (!text) { fclose(f); return -1; }
    size_t got = fread(text, 1, (size_t)size, f);
    fclose(f);
    text[got] = '\0';
    int rc = lex_source(ctx, text);
    free(text);
    return rc;
}

/* ── Symbol table ─────────────────────────────────────────── */

int sym_add(SymbolTable *st, const char *name, uint16_t address) {
    if (st->count >= MAX_LABELS) return -1;
    if (sym_find(st, name) >= 0) return -1;
    strncpy(st->entries[st->count].name, name, MAX_LABEL_LEN - 1);
    st->entries[st->count].name[MAX_LABEL_LEN - 1] = '\0';
    st->entries[st->count].address = address;
    st->count++;
    return 0;
}

int sym_find(const SymbolTable *st, const char *name) {
    for (int i = 0; i < st->count; i++)
        if (strcmp(st->entries[i].name, name) == 0) return i;
    return -1;
}

uint16_t sym_resolve(const SymbolTable *st, const char *name, int *found) {
    int i = sym_find(st, name);
    if (found) *found = i >= 0;
    return i >= 0 ? st->entries[i].address : 0;
}

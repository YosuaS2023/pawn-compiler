/*  Pawn compiler - Modern Diagnostic Engine
 *
 *  Clang/Rust-style snippet rendering, O(1) lazy SourceManager,
 *  tab-aware caret alignment, ANSI color detection, and NDJSON output.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#if defined(_WIN32) || defined(__WIN32__)
#  define WIN32_LEAN_AND_MEAN
#  include <windows.h>
#  include <io.h>
#else
#  if defined(HAVE_UNISTD_H)
#    include <unistd.h>
#  endif
#  include <time.h>
#endif

#include "sc_diag.h"

/* -------------------------------------------------------------------------
 * SourceManager (Lazy-loaded file content + O(1) line offset index)
 * ------------------------------------------------------------------------- */

typedef struct s_source_file {
    char     *filename;
    char     *content;
    size_t    content_size;
    uint32_t *line_offsets; /* 0-based byte offset for each 1-based line */
    int       line_count;
    int       loaded;
} source_file_t;

static source_file_t *sm_files = NULL;
static int            sm_count = 0;
static int            sm_cap   = 0;

static diag_mode_t    g_diag_mode  = DIAG_MODE_AUTO;
static color_mode_t   g_color_mode = COLOR_AUTO;
static int            g_tabsize    = 4;
static int            g_ansi_color = -1; /* -1 = uninitialized */

#define MAX_PENDING_NOTES 8
static diag_note_t g_pending_notes[MAX_PENDING_NOTES];
static char        g_pending_msgs[MAX_PENDING_NOTES][256];
static int         g_pending_count = 0;

static char *diag_strdup(const char *s)
{
    size_t len;
    char *p;
    if (s == NULL)
        return NULL;
    len = strlen(s);
    p = (char *)malloc(len + 1);
    if (p != NULL)
        memcpy(p, s, len + 1);
    return p;
}

void diag_init(void)
{
    diag_shutdown();
    g_ansi_color = -1;
    g_pending_count = 0;
}

void diag_shutdown(void)
{
    int i;
    for (i = 0; i < sm_count; i++) {
        free(sm_files[i].filename);
        free(sm_files[i].content);
        free(sm_files[i].line_offsets);
    }
    free(sm_files);
    sm_files = NULL;
    sm_count = 0;
    sm_cap   = 0;
    g_pending_count = 0;
}

int diag_find_file(const char *filename)
{
    int i;
    if (filename == NULL || filename[0] == '\0')
        return -1;
    for (i = 0; i < sm_count; i++) {
        if (strcmp(sm_files[i].filename, filename) == 0)
            return i;
    }
    return -1;
}

int diag_register_file(const char *filename)
{
    int idx;
    source_file_t *new_arr;
    int new_cap;

    if (filename == NULL || filename[0] == '\0')
        return -1;

    idx = diag_find_file(filename);
    if (idx >= 0)
        return idx;

    if (sm_count >= sm_cap) {
        new_cap = (sm_cap == 0) ? 16 : sm_cap * 2;
        new_arr = (source_file_t *)realloc(sm_files, (size_t)new_cap * sizeof(source_file_t));
        if (new_arr == NULL)
            return -1;
        sm_files = new_arr;
        sm_cap = new_cap;
    }

    idx = sm_count++;
    memset(&sm_files[idx], 0, sizeof(source_file_t));
    sm_files[idx].filename = diag_strdup(filename);
    return idx;
}

const char *diag_get_filename(int file_id)
{
    if (file_id < 0 || file_id >= sm_count)
        return NULL;
    return sm_files[file_id].filename;
}

static void sm_lazy_load(source_file_t *sf)
{
    FILE *fp;
    long fsz;
    size_t nread;
    size_t i;
    int cap;
    uint32_t *offs;

    if (sf->loaded)
        return;
    sf->loaded = 1;

    if (sf->filename == NULL)
        return;
    fp = fopen(sf->filename, "rb");
    if (fp == NULL)
        return;

    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return;
    }
    fsz = ftell(fp);
    if (fsz <= 0 || fsz > 64 * 1024 * 1024) {
        fclose(fp);
        return;
    }
    rewind(fp);

    sf->content = (char *)malloc((size_t)fsz + 1);
    if (sf->content == NULL) {
        fclose(fp);
        return;
    }
    nread = fread(sf->content, 1, (size_t)fsz, fp);
    fclose(fp);
    sf->content[nread] = '\0';
    sf->content_size = nread;

    /* Build line_offsets */
    cap = 128;
    offs = (uint32_t *)malloc((size_t)cap * sizeof(uint32_t));
    if (offs == NULL)
        return;

    sf->line_count = 0;
    offs[sf->line_count++] = 0;

    for (i = 0; i < nread; i++) {
        if (sf->content[i] == '\r') {
            if (i + 1 < nread && sf->content[i + 1] == '\n')
                i++;
            if (i + 1 <= nread) {
                if (sf->line_count >= cap) {
                    cap *= 2;
                    offs = (uint32_t *)realloc(offs, (size_t)cap * sizeof(uint32_t));
                    if (offs == NULL)
                        return;
                }
                offs[sf->line_count++] = (uint32_t)(i + 1);
            }
        } else if (sf->content[i] == '\n') {
            if (i + 1 <= nread) {
                if (sf->line_count >= cap) {
                    cap *= 2;
                    offs = (uint32_t *)realloc(offs, (size_t)cap * sizeof(uint32_t));
                    if (offs == NULL)
                        return;
                }
                offs[sf->line_count++] = (uint32_t)(i + 1);
            }
        }
    }
    sf->line_offsets = offs;
}

const char *diag_get_line(int file_id, int line_1based, size_t *out_len)
{
    source_file_t *sf;
    uint32_t start, end;

    if (out_len != NULL)
        *out_len = 0;
    if (file_id < 0 || file_id >= sm_count || line_1based <= 0)
        return NULL;

    sf = &sm_files[file_id];
    if (!sf->loaded)
        sm_lazy_load(sf);

    if (sf->content == NULL || sf->line_offsets == NULL || line_1based > sf->line_count)
        return NULL;

    start = sf->line_offsets[line_1based - 1];
    if (line_1based < sf->line_count)
        end = sf->line_offsets[line_1based];
    else
        end = (uint32_t)sf->content_size;

    while (end > start && (sf->content[end - 1] == '\n' || sf->content[end - 1] == '\r'))
        end--;

    if (out_len != NULL)
        *out_len = (size_t)(end - start);
    return sf->content + start;
}

/* -------------------------------------------------------------------------
 * Configuration & Color Detection
 * ------------------------------------------------------------------------- */

static int detect_stderr_tty(void)
{
#if defined(_WIN32) || defined(__WIN32__)
    return _isatty(_fileno(stderr)) ? 1 : 0;
#elif defined(HAVE_UNISTD_H)
    return isatty(STDERR_FILENO) ? 1 : 0;
#else
    return 0;
#endif
}

static int detect_ansi_color(color_mode_t mode)
{
    if (mode == COLOR_NEVER)
        return 0;
    if (mode == COLOR_ALWAYS)
        return 1;
    if (getenv("NO_COLOR") != NULL)
        return 0;

#if defined(_WIN32) || defined(__WIN32__)
    if (!_isatty(_fileno(stderr)))
        return 0;
    {
        HANDLE hErr = GetStdHandle(STD_ERROR_HANDLE);
        if (hErr != INVALID_HANDLE_VALUE && hErr != NULL) {
            DWORD dwMode = 0;
            if (GetConsoleMode(hErr, &dwMode)) {
                if (SetConsoleMode(hErr, dwMode | 0x0004 /* ENABLE_VIRTUAL_TERMINAL_PROCESSING */))
                    return 1;
            }
        }
    }
    return 0;
#elif defined(HAVE_UNISTD_H)
    return isatty(STDERR_FILENO) ? 1 : 0;
#else
    return 0;
#endif
}

void diag_configure(diag_mode_t mode, color_mode_t color, int tabsize)
{
    g_diag_mode  = mode;
    g_color_mode = color;
    g_tabsize    = (tabsize > 0 && tabsize <= 16) ? tabsize : 4;
    g_ansi_color = -1;
}

int diag_is_modern_active(int has_errfile)
{
    if (has_errfile)
        return 0;
    if (g_diag_mode == DIAG_MODE_MODERN)
        return 1;
    if (g_diag_mode == DIAG_MODE_LEGACY || g_diag_mode == DIAG_MODE_JSON)
        return 0;
    /* DIAG_MODE_AUTO */
    return detect_stderr_tty();
}

int diag_is_json_active(int has_errfile)
{
    if (has_errfile)
        return 0;
    return (g_diag_mode == DIAG_MODE_JSON) ? 1 : 0;
}

static int use_color(void)
{
    if (g_ansi_color < 0)
        g_ansi_color = detect_ansi_color(g_color_mode);
    return g_ansi_color;
}

/* -------------------------------------------------------------------------
 * Pending notes API
 * ------------------------------------------------------------------------- */

void diag_clear_pending_notes(void)
{
    g_pending_count = 0;
}

void diag_add_pending_note(const char *kind, const char *message,
                           const source_span_t *span, const char *caret_label)
{
    int idx;
    if (g_pending_count >= MAX_PENDING_NOTES || message == NULL)
        return;
    idx = g_pending_count++;
    strncpy(g_pending_msgs[idx], message, sizeof(g_pending_msgs[idx]) - 1);
    g_pending_msgs[idx][sizeof(g_pending_msgs[idx]) - 1] = '\0';

    g_pending_notes[idx].kind        = (kind != NULL) ? kind : "note";
    g_pending_notes[idx].message     = g_pending_msgs[idx];
    g_pending_notes[idx].caret_label = caret_label;
    if (span != NULL) {
        g_pending_notes[idx].span = *span;
    } else {
        memset(&g_pending_notes[idx].span, 0, sizeof(source_span_t));
        g_pending_notes[idx].span.file_id = -1;
        g_pending_notes[idx].span.macro_file_id = -1;
    }
}

int diag_get_pending_notes(diag_note_t **out_notes)
{
    if (out_notes != NULL)
        *out_notes = g_pending_notes;
    return g_pending_count;
}

/* -------------------------------------------------------------------------
 * Rendering Helpers
 * ------------------------------------------------------------------------- */

#define C_RESET   "\x1b[0m"
#define C_BOLD    "\x1b[1m"
#define C_RED     "\x1b[1;31m"
#define C_YELLOW  "\x1b[1;33m"
#define C_CYAN    "\x1b[1;36m"
#define C_GREEN   "\x1b[1;32m"
#define C_DIM     "\x1b[2m"

static const char *col_str(const char *ansi)
{
    return use_color() ? ansi : "";
}

static void expand_tabs(const char *raw, size_t raw_len, int tab_w,
                        char *vis_buf, size_t vis_cap,
                        int *col_map, size_t map_cap, size_t *out_vis_len)
{
    size_t v = 0;
    size_t i;
    if (tab_w <= 0)
        tab_w = 4;

    for (i = 0; i < raw_len && v + (size_t)tab_w + 1 < vis_cap; i++) {
        if (i < map_cap)
            col_map[i] = (int)v;
        if (raw[i] == '\t') {
            int spaces = tab_w - (int)(v % (size_t)tab_w);
            int s;
            for (s = 0; s < spaces; s++)
                vis_buf[v++] = ' ';
        } else if (raw[i] != '\r' && raw[i] != '\n') {
            vis_buf[v++] = raw[i];
        }
    }
    if (raw_len < map_cap)
        col_map[raw_len] = (int)v;
    vis_buf[v] = '\0';
    if (out_vis_len != NULL)
        *out_vis_len = v;
}

static int num_digits(int n)
{
    int d = 1;
    while (n >= 10) {
        n /= 10;
        d++;
    }
    return d;
}

static void render_snippet(const source_span_t *span, const char *caret_color,
                           const char *label, char caret_char)
{
    const char *raw_line;
    size_t raw_len = 0;
    int max_line, gutter_w;
    int ctx_line;
    char vis_buf[4096];
    int col_map[4096];
    size_t vis_len = 0;
    int vis_start = 0, vis_end = 1;
    int win_start = 0, win_end = 0;
    int has_left_ellipsis = 0, has_right_ellipsis = 0;
    const char *fname;

    if (span == NULL || span->file_id < 0 || span->line <= 0)
        return;

    fname = diag_get_filename(span->file_id);
    if (fname == NULL)
        return;

    raw_line = diag_get_line(span->file_id, span->line, &raw_len);
    if (raw_line == NULL)
        return;

    max_line = span->line + 1;
    gutter_w = num_digits(max_line);
    if (gutter_w < 2)
        gutter_w = 2;

    fprintf(stderr, " %*s%s-->%s %s:%d",
            gutter_w, "", col_str(C_CYAN), col_str(C_RESET),
            fname, span->line);
    if (span->col_start > 0)
        fprintf(stderr, ":%d", span->col_start);
    fprintf(stderr, "\n");

    fprintf(stderr, " %*s %s|%s\n", gutter_w, "", col_str(C_CYAN), col_str(C_RESET));

    /* Context line before (line - 1) */
    if (span->line > 1) {
        size_t prev_len = 0;
        const char *prev_raw = diag_get_line(span->file_id, span->line - 1, &prev_len);
        if (prev_raw != NULL && prev_len > 0) {
            expand_tabs(prev_raw, prev_len, g_tabsize, vis_buf, sizeof(vis_buf),
                        col_map, sizeof(col_map)/sizeof(col_map[0]), &vis_len);
            if (vis_len > 120)
                vis_buf[120] = '\0';
            fprintf(stderr, " %s%*d |%s %s%s%s\n",
                    col_str(C_CYAN), gutter_w, span->line - 1, col_str(C_RESET),
                    col_str(C_DIM), vis_buf, col_str(C_RESET));
        }
    }

    /* Target line */
    expand_tabs(raw_line, raw_len, g_tabsize, vis_buf, sizeof(vis_buf),
                col_map, sizeof(col_map)/sizeof(col_map[0]), &vis_len);

    if (span->col_start > 0 && (size_t)(span->col_start - 1) <= raw_len) {
        size_t cs = (size_t)(span->col_start - 1);
        size_t ce = (span->col_end > span->col_start) ? (size_t)(span->col_end - 1) : (cs + 1);
        if (ce > raw_len)
            ce = raw_len;
        if (cs < sizeof(col_map)/sizeof(col_map[0]))
            vis_start = col_map[cs];
        if (ce < sizeof(col_map)/sizeof(col_map[0]))
            vis_end = col_map[ce];
        if (vis_end <= vis_start)
            vis_end = vis_start + 1;
    } else {
        /* Fallback: point to first non-whitespace token */
        size_t k = 0;
        while (k < vis_len && vis_buf[k] == ' ')
            k++;
        vis_start = (int)k;
        vis_end = (k < vis_len) ? (int)(vis_len) : (vis_start + 1);
        if (vis_end - vis_start > 40)
            vis_end = vis_start + 40;
    }

    /* Horizontal windowing if line > 120 cols */
    win_start = 0;
    win_end = (int)vis_len;
    if ((int)vis_len > 120) {
        win_start = vis_start - 40;
        if (win_start < 0)
            win_start = 0;
        win_end = win_start + 115;
        if (win_end > (int)vis_len)
            win_end = (int)vis_len;
        if (win_start > 0)
            has_left_ellipsis = 1;
        if (win_end < (int)vis_len)
            has_right_ellipsis = 1;
    }

    fprintf(stderr, " %s%*d |%s %s%.*s%s\n",
            col_str(C_CYAN), gutter_w, span->line, col_str(C_RESET),
            has_left_ellipsis ? "..." : "",
            win_end - win_start, vis_buf + win_start,
            has_right_ellipsis ? "..." : "");

    /* Caret line */
    {
        int rel_start = (vis_start - win_start) + (has_left_ellipsis ? 3 : 0);
        int caret_len = vis_end - vis_start;
        int i;
        if (rel_start < 0)
            rel_start = 0;
        if (caret_len < 1)
            caret_len = 1;
        if (caret_len > 80)
            caret_len = 80;

        fprintf(stderr, " %*s %s|%s ", gutter_w, "", col_str(C_CYAN), col_str(C_RESET));
        for (i = 0; i < rel_start; i++)
            fputc(' ', stderr);
        fprintf(stderr, "%s", col_str(caret_color));
        for (i = 0; i < caret_len; i++)
            fputc(caret_char, stderr);
        if (label != NULL && label[0] != '\0')
            fprintf(stderr, " %s", label);
        fprintf(stderr, "%s\n", col_str(C_RESET));
    }

    /* Context line after (line + 1) */
    ctx_line = span->line + 1;
    {
        size_t next_len = 0;
        const char *next_raw = diag_get_line(span->file_id, ctx_line, &next_len);
        if (next_raw != NULL && next_len > 0) {
            expand_tabs(next_raw, next_len, g_tabsize, vis_buf, sizeof(vis_buf),
                        col_map, sizeof(col_map)/sizeof(col_map[0]), &vis_len);
            if (vis_len > 120)
                vis_buf[120] = '\0';
            fprintf(stderr, " %s%*d |%s %s%s%s\n",
                    col_str(C_CYAN), gutter_w, ctx_line, col_str(C_RESET),
                    col_str(C_DIM), vis_buf, col_str(C_RESET));
        }
    }
    fprintf(stderr, " %*s %s|%s\n", gutter_w, "", col_str(C_CYAN), col_str(C_RESET));
}

static void json_print_escaped(FILE *fp, const char *s)
{
    const unsigned char *p = (const unsigned char *)s;
    fputc('"', fp);
    if (p != NULL) {
        while (*p != '\0') {
            unsigned char c = *p++;
            switch (c) {
            case '"':  fputs("\\\"", fp); break;
            case '\\': fputs("\\\\", fp); break;
            case '\n': fputs("\\n", fp);  break;
            case '\r': fputs("\\r", fp);  break;
            case '\t': fputs("\\t", fp);  break;
            default:
                if (c < 0x20)
                    fprintf(fp, "\\u%04x", (unsigned int)c);
                else
                    fputc((int)c, fp);
                break;
            }
        }
    }
    fputc('"', fp);
}

static void diag_emit_json(const diagnostic_t *diag)
{
    const char *sev_str = "error";
    char prefix_ch = 'E';
    const char *fname;
    int i;

    if (diag->severity == DIAG_SEV_FATAL) {
        sev_str = "fatal";
        prefix_ch = 'F';
    } else if (diag->severity == DIAG_SEV_WARNING) {
        sev_str = "warning";
        prefix_ch = 'W';
    } else if (diag->severity == DIAG_SEV_NOTE) {
        sev_str = "note";
        prefix_ch = 'N';
    }

    fprintf(stderr, "{\"severity\":\"%s\",\"code\":\"%c%03d\",\"message\":",
            sev_str, prefix_ch, diag->code);
    json_print_escaped(stderr, diag->message);

    fname = diag_get_filename(diag->primary_span.file_id);
    fprintf(stderr, ",\"span\":{\"file\":");
    json_print_escaped(stderr, fname != NULL ? fname : "");
    fprintf(stderr, ",\"line\":%d,\"col_start\":%d,\"col_end\":%d}",
            diag->primary_span.line,
            diag->primary_span.col_start,
            diag->primary_span.col_end);

    fprintf(stderr, ",\"notes\":[");
    for (i = 0; i < diag->note_count; i++) {
        const diag_note_t *n = &diag->notes[i];
        const char *nfname = diag_get_filename(n->span.file_id);
        if (i > 0)
            fputc(',', stderr);
        fprintf(stderr, "{\"kind\":");
        json_print_escaped(stderr, n->kind);
        fprintf(stderr, ",\"message\":");
        json_print_escaped(stderr, n->message);
        if (nfname != NULL && n->span.line > 0) {
            fprintf(stderr, ",\"span\":{\"file\":");
            json_print_escaped(stderr, nfname);
            fprintf(stderr, ",\"line\":%d,\"col_start\":%d,\"col_end\":%d}",
                    n->span.line, n->span.col_start, n->span.col_end);
        } else {
            fprintf(stderr, ",\"span\":null");
        }
        fputc('}', stderr);
    }
    fprintf(stderr, "]}\n");
    fflush(stderr);
}

void diag_emit(const diagnostic_t *diag)
{
    const char *sev_label = "error";
    const char *sev_color = C_RED;
    char code_prefix = 'E';
    int i;

    if (diag == NULL)
        return;

    if (g_diag_mode == DIAG_MODE_JSON) {
        diag_emit_json(diag);
        return;
    }

    switch (diag->severity) {
    case DIAG_SEV_FATAL:
        sev_label = "fatal";
        sev_color = C_RED;
        code_prefix = 'F';
        break;
    case DIAG_SEV_WARNING:
        sev_label = "warning";
        sev_color = C_YELLOW;
        code_prefix = 'W';
        break;
    case DIAG_SEV_NOTE:
        sev_label = "note";
        sev_color = C_CYAN;
        code_prefix = 'N';
        break;
    default:
        break;
    }

    if (diag->code > 0) {
        fprintf(stderr, "%s%s[%c%03d]%s%s: %s%s\n",
                col_str(sev_color), sev_label, code_prefix, diag->code, col_str(C_RESET),
                col_str(C_BOLD), diag->message != NULL ? diag->message : "", col_str(C_RESET));
    } else {
        fprintf(stderr, "%s%s%s%s: %s%s\n",
                col_str(sev_color), sev_label, col_str(C_RESET),
                col_str(C_BOLD), diag->message != NULL ? diag->message : "", col_str(C_RESET));
    }

    render_snippet(&diag->primary_span, sev_color, diag->primary_label, '^');

    if (diag->primary_span.is_macro && diag->primary_span.macro_name[0] != '\0') {
        fprintf(stderr, " = %snote%s: expanded from macro '%s'\n",
                col_str(C_CYAN), col_str(C_RESET), diag->primary_span.macro_name);
        if (diag->primary_span.macro_file_id >= 0 && diag->primary_span.macro_line > 0) {
            source_span_t mspan;
            memset(&mspan, 0, sizeof(mspan));
            mspan.file_id = diag->primary_span.macro_file_id;
            mspan.line    = diag->primary_span.macro_line;
            render_snippet(&mspan, C_CYAN, "macro defined here", '~');
        }
    }

    for (i = 0; i < diag->note_count; i++) {
        const diag_note_t *n = &diag->notes[i];
        int is_help = (n->kind != NULL && strcmp(n->kind, "help") == 0);
        const char *nc = is_help ? C_GREEN : C_CYAN;
        fprintf(stderr, " = %s%s%s: %s\n",
                col_str(nc), n->kind != NULL ? n->kind : "note", col_str(C_RESET),
                n->message != NULL ? n->message : "");
        if (n->span.file_id >= 0 && n->span.line > 0)
            render_snippet(&n->span, nc, n->caret_label, '-');
    }

    fflush(stderr);
}

void diag_print_summary(int errors, int warnings, double elapsed_sec, const char *cache_status)
{
    if (!diag_is_modern_active(0))
        return;

    if (errors > 0) {
        fprintf(stderr, "%sCompilation failed%s: %d error%s, %d warning%s emitted",
                col_str(C_RED), col_str(C_RESET),
                errors, errors == 1 ? "" : "s",
                warnings, warnings == 1 ? "" : "s");
    } else if (warnings > 0) {
        fprintf(stderr, "%sCompilation finished with warnings%s: %d warning%s emitted",
                col_str(C_YELLOW), col_str(C_RESET),
                warnings, warnings == 1 ? "" : "s");
    } else {
        fprintf(stderr, "%sCompilation succeeded%s",
                col_str(C_GREEN), col_str(C_RESET));
    }

    if (cache_status != NULL && cache_status[0] != '\0')
        fprintf(stderr, " (finished in %.2fs, cache: %s)\n", elapsed_sec, cache_status);
    else
        fprintf(stderr, " (finished in %.2fs)\n", elapsed_sec);

    fflush(stderr);
}

double diag_now_sec(void)
{
#if defined(_WIN32) || defined(__WIN32__)
    LARGE_INTEGER freq, cnt;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&cnt);
    return (double)cnt.QuadPart / (double)freq.QuadPart;
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
#endif
}

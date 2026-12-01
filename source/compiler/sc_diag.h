/*  Pawn compiler - Modern Diagnostic Engine
 *
 *  Copyright (c) 2026
 *
 *  This software is provided "as-is", without any express or implied warranty.
 */

#ifndef SC_DIAG_H
#define SC_DIAG_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    DIAG_MODE_AUTO   = 0, /* modern if TTY & !errfname, else legacy */
    DIAG_MODE_MODERN = 1, /* Clang/Rust-style snippet */
    DIAG_MODE_LEGACY = 2, /* classic file(line) : error XXX: msg */
    DIAG_MODE_JSON   = 3  /* NDJSON for IDE / LSP */
} diag_mode_t;

typedef enum {
    COLOR_AUTO   = 0,
    COLOR_ALWAYS = 1,
    COLOR_NEVER  = 2
} color_mode_t;

typedef enum {
    DIAG_SEV_ERROR   = 0,
    DIAG_SEV_FATAL   = 1,
    DIAG_SEV_WARNING = 2,
    DIAG_SEV_NOTE    = 3
} diag_severity_t;

typedef struct s_source_span {
    int  file_id;       /* index into SourceManager (-1 if unknown) */
    int  line;          /* 1-based line number */
    int  col_start;     /* 1-based byte column start (0 if unknown) */
    int  col_end;       /* 1-based byte column end exclusive (0 if unknown) */
    int  is_macro;      /* 1 if expanded from macro */
    int  macro_file_id; /* file where #define was located (-1 if unknown) */
    int  macro_line;    /* line where #define was located */
    char macro_name[64];
} source_span_t;

typedef struct s_diag_note {
    const char   *kind;        /* "note" or "help" */
    const char   *message;
    source_span_t span;        /* file_id == -1 if no snippet */
    const char   *caret_label; /* optional inline label */
} diag_note_t;

typedef struct s_diagnostic {
    diag_severity_t severity;
    int             code;          /* Pawn error/warning code (1..299) */
    const char     *message;       /* formatted message (without trailing newline) */
    source_span_t   primary_span;
    const char     *primary_label; /* optional */
    diag_note_t    *notes;
    int             note_count;
} diagnostic_t;

/* SourceManager API */
void        diag_init(void);
void        diag_shutdown(void);
int         diag_register_file(const char *filename);
int         diag_find_file(const char *filename);
const char *diag_get_filename(int file_id);
const char *diag_get_line(int file_id, int line_1based, size_t *out_len);

/* Configuration & Query */
void        diag_configure(diag_mode_t mode, color_mode_t color, int tabsize);
int         diag_is_modern_active(int has_errfile);
int         diag_is_json_active(int has_errfile);

/* Pending notes helper (used by error_suggest before calling error()) */
void        diag_clear_pending_notes(void);
void        diag_add_pending_note(const char *kind, const char *message,
                                  const source_span_t *span, const char *caret_label);
int         diag_get_pending_notes(diag_note_t **out_notes);

/* Rendering & Timing */
void        diag_emit(const diagnostic_t *diag);
void        diag_print_summary(int errors, int warnings, double elapsed_sec, const char *cache_status);
double      diag_now_sec(void);

#ifdef __cplusplus
}
#endif

#endif /* SC_DIAG_H */

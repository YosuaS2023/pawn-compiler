/*  Pawn compiler - Compiler Cache Subsystem (Tier 1 Stream + Tier 2 .pcache)
 *
 *  Copyright (c) 2026
 *
 *  This software is provided "as-is", without any express or implied warranty.
 */

#ifndef SC_CACHE_H
#define SC_CACHE_H

#include <stddef.h>
#include <stdint.h>
#include "memfile.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    CACHE_OFF  = 0,
    CACHE_MEM  = 1, /* Tier 1: Pass-1 -> Pass-2 In-Memory Stream Cache */
    CACHE_AUTO = 2, /* Tier 1 + Tier 2 (.pcache disk cache) */
    CACHE_DISK = 3  /* Tier 1 + Tier 2 (.pcache disk cache) */
} cache_mode_t;

/* Stream line flags */
#define SLF_MACRO_EXPANDED 0x01
#define SLF_EMPTY          0x02
#define SLF_DIRECTIVE      0x04
#define SLF_TERM           0x08
#define SLF_INDENT_NOWARN  0x10

typedef struct s_stream_line_meta {
    uint32_t offset;      /* byte offset in text_buf */
    uint16_t length;      /* line byte length (excluding NUL) */
    int16_t  file_id;     /* SourceManager file_id */
    int16_t  fcurrent;    /* Pawn fcurrent */
    int32_t  orig_line;   /* Pawn fline */
    uint8_t  flags;       /* SLF_* */
    uint8_t  iflevel;     /* Pawn iflevel at this line */
} stream_line_meta_t;

typedef struct s_pass_stream {
    memfile_t          *text_buf;
    stream_line_meta_t *lines;
    size_t              line_count;
    size_t              line_cap;
    size_t              read_cursor;
    int                 recording;
    int                 replaying;
} pass_stream_t;

/* Global cache lifecycle */
void     cache_init(void);
void     cache_shutdown(void);
void     cache_configure(cache_mode_t mode, const char *dir, int show_stats);
cache_mode_t cache_get_mode(void);
const char  *cache_get_status_str(void);

/* Tier 1: Pass-1 -> Pass-2 In-Memory Stream Cache */
void     cache_stream_init(pass_stream_t *ps);
void     cache_stream_reset_for_record(pass_stream_t *ps);
void     cache_stream_append(pass_stream_t *ps, const unsigned char *line,
                             int16_t file_id, int16_t fcurrent,
                             int32_t orig_line, uint8_t flags, uint8_t iflevel);
void     cache_stream_begin_replay(pass_stream_t *ps);
int      cache_stream_next(pass_stream_t *ps, unsigned char *out_pline,
                           size_t max_len, int16_t *out_file_id,
                           int16_t *out_fcurrent, int32_t *out_line,
                           uint8_t *out_flags, uint8_t *out_iflevel);
void     cache_stream_free(pass_stream_t *ps);

/* Tier 2: Dependency tracking & .pcache disk snapshot */
void     cache_reset_deps(void);
void     cache_record_dep(const char *path);
uint64_t cache_hash_bytes(const void *data, size_t len, uint64_t seed);
uint64_t cache_compute_flags_hash(int ver_int, int cell_size, int sc_debug,
                                  int pc_optimize, int sc_packstr,
                                  int sc_needsemicolon, int sc_dataalign,
                                  int pc_compat, int sc_ctrlchar,
                                  const char *extra_flags);
int      cache_try_restore(const char *src_path, const char *amx_path, uint64_t flags_hash);
int      cache_save(const char *src_path, const char *amx_path, uint64_t flags_hash);

#ifdef __cplusplus
}
#endif

#endif /* SC_CACHE_H */

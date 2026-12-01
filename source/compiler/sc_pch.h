/*  Pawn compiler - Precompiled Header State Snapshot (#pragma cache_point)
 *
 *  Copyright (c) 2026
 *
 *  This software is provided "as-is", without any express or implied warranty.
 */

#ifndef SC_PCH_H
#define SC_PCH_H

#include <stdio.h>
#include <stdint.h>
#include "sc_cache.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Lifecycle */
void pch_init(void);
void pch_shutdown(void);

/* Checkpoint state query */
int  pch_is_loaded(void);
int  pch_has_checkpoint(void);
void pch_mark_checkpoint(const char *main_src, int line, const void *fpos_ptr, size_t fpos_size);

/* Pass 1 & Pass 2 integration */
int  pch_try_load(const char *main_src, uint64_t flags_hash);
int  pch_restore_pass1_state(void *inpf_org_handle, char *inpfname_buf, int *out_fline);
void pch_capture_pass1_state(void);
pass_stream_t *pch_get_pass2_stream(void);
void pch_begin_pass2_replay(void);
void pch_restore_pass2_subst(void);
void pch_seek_pass1_checkpoint(void *inpf_org_handle, int *out_fline);
int  pch_restore_for_reparse(void *inpf_org_handle, int *out_fline);
int  pch_resume_after_pass2_replay(void *inpf_org_handle, char *inpfname_buf, const char *main_src, int *out_fline);

/* Save .pch to disk at end of successful compile */
int  pch_save_to_disk(const char *main_src, uint64_t flags_hash);

#ifdef __cplusplus
}
#endif

#endif /* SC_PCH_H */

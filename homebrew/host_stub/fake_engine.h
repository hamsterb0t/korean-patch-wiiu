/* Scripted stand-in for the kopatch engine (kp_* of engine/include/kopatch.h), host tests only. */
#ifndef FAKE_ENGINE_H
#define FAKE_ENGINE_H

#include "kopatch.h"

#define FAKE_MAX_FILES 32

typedef struct {
    /* kp_manifest_load */
    int load_rc;                   /* <0: fail with load_err */
    const char *load_err;
    const char *package, *version;
    size_t file_count;
    const char *paths[FAKE_MAX_FILES];
    uint64_t orig_size[FAKE_MAX_FILES];

    /* current "console" state of every file; kp_apply/kp_restore change it like the real thing */
    kp_state state[FAKE_MAX_FILES];

    int leftover[FAKE_MAX_FILES];  /* 1: kp_status finds .kpold/.kptmp of an interrupted run */

    /* kp_apply / kp_restore scripting */
    int fail_index;                /* -1: none; else this file gets KP_EV_FAILED with fail_msg */
    const char *fail_msg;
    int not_ready;                 /* 1: kp_apply checks the files, reports fail_index and installs nothing */
    uint64_t space[2]; int space_rc[2]; /* what kp_options.free_space answered: SD card, system storage */
    int recover_index;             /* -1: none; else a KP_EV_RECOVERED event comes first for it */
    int apply_rc, restore_rc, status_rc;

    /* observations */
    int load_calls, status_calls, apply_calls, restore_calls, free_calls, live_manifests;
    int busy_at_apply, busy_at_restore; /* value of *busy_flag when kp_apply/kp_restore ran */
    const int *busy_flag;
    kp_options last_status_opt, last_apply_opt, last_restore_opt;
} fake_engine;

extern fake_engine g_fake;
void fake_reset(void);

#endif

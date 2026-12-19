/* The runner's command line: the options, their parse, --help and
   --version. docs/runner.md describes them for users. */
#ifndef COGMASTER_RUNNER_ARGS_H
#define COGMASTER_RUNNER_ARGS_H

#include <stdint.h>

/* One --png request. */
typedef struct cogmaster__png_request {
    uint32_t frame;
    const char *path;
} cogmaster__png_request;

typedef struct cogmaster__run_options {
    uint32_t frames;
    int bench;
    int hash;
    int hash_audio; /* --hash-audio: print the transition and sample hashes */
    const char *input;
    const char *expect;
    const char *save_dir;
    uint32_t save_interval; /* --save-interval: flush after every Nth frame; 0 is off */
    uint32_t port1, port2;
    int port1_given, port2_given; /* 0 for auto: the library's default for the content */
    uint32_t machine;             /* COGMASTER_MACHINE_*; AUTO is resolved from the file */
    uint32_t video_mode;
    uint32_t region, tv;    /* COGMASTER_REGION_* and COGMASTER_TV_* */
    int machine_given;      /* --machine was spelled, even as auto */
    int region_given;       /* --region was spelled, even as auto */
    int video_mode_given;   /* --video-mode was spelled, even as auto */
    uint32_t fm;            /* COGMASTER_FM_*; AUTO is the library's default for the region */
    int fm_given;           /* --fm was spelled */
    const char *file;       /* the cartridge image, or NULL for the test card */
    int probe;              /* --probe: print the file's report, run nothing */
    int mailbox_check;      /* --mailbox-check: check a typed session, run nothing */
    int trace;              /* --trace first-fault */
    int mailbox;            /* --mailbox: stop at the mailbox's done status and print it */
    int eyes;               /* --eyes: count the 3-D glasses eyes and print one line */
    int diagnose;           /* --diagnose: run 1800 frames and print one line of facts */
    int boot_given;         /* --boot was spelled, fast or bios */
    int boot_bios;          /* --boot bios: start from the BIOS image named by bios */
    const char *bios;       /* --bios FILE, or NULL */
    uint16_t cheat_address; /* --cheat CODE decoded at parse time */
    uint8_t cheat_data;
    uint16_t cheat_compare;
    uint32_t cheat_kind;          /* the decoder's COGMASTER_CHEAT_KIND_* for the code */
    int cheat_has_compare;        /* the decoded code gates its substitution on a compare byte */
    int cheat_given;              /* --cheat was spelled */
    cogmaster__png_request *pngs; /* room for one per argument */
    uint32_t png_count;
    int printed; /* --help or --version ran; nothing else to do */
} cogmaster__run_options;

/* Fills o from the command line. Returns 0 when the options are valid, else
   the usage status after a usage message on standard error. --help and
   --version print here and set o->printed. o->pngs must have room for argc
   entries. */
int cogmaster__parse_options(int argc, char **argv, cogmaster__run_options *o);

/* The option word for a COGMASTER_DEVICE_* value: pad, none, paddle, sports or lphaser. */
const char *cogmaster__device_name(uint32_t device);

#endif /* COGMASTER_RUNNER_ARGS_H */

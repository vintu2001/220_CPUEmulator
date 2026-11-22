#ifndef VIEWS_H
#define VIEWS_H

#include <stdint.h>
#include <stdio.h>
#include "display.h"

/* ============================================================
   The emulator's commands: isa, run, step, layout.
   Each returns the process exit status (0 = program halted
   normally, 1 = load error or CPU fault).
   ============================================================ */

#define MAX_RAM_WINDOWS 8
#define MAX_RAM_NAMES   16

typedef struct {
    uint16_t base;
    uint16_t length;
} RamWindow;

typedef struct {
    const char *path;                 /* .bin or .mc program          */
    uint64_t    max_instructions;     /* 0 = no limit                 */
    int         every_tick;           /* step: full state every tick  */
    int         interactive;          /* step: wait for Enter         */
    const char *call_name;            /* layout: e.g. "multiply"      */
    int         call_args;            /* layout: arguments in R0..    */
    RamWindow   windows[MAX_RAM_WINDOWS];
    int         window_count;         /* 0 = default Data window      */
    RamName     names[MAX_RAM_NAMES];
    int         name_count;
} ViewOptions;

void view_isa(FILE *f);
int  view_run(const ViewOptions *opt);
int  view_step(const ViewOptions *opt);
int  view_layout(const ViewOptions *opt);

#endif /* VIEWS_H */

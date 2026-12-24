/* NTVDMEX -- An NTVDM replacement for Microsoft Windows
 *
 * The protected-mode I/O fast path (#427): a trial, off unless cfg\pmfastio.flag exists.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 Matthew Layton
 */

#ifndef NTVDMEX_HOST_PM_FAST_H
#define NTVDMEX_HOST_PM_FAST_H

#include <windows.h>

extern BOOL g_PmFastOn;

/* Reads the knob and prepares the stubs' page. Once per client session. */
VOID PmFastInitialize(volatile BYTE *tib);

/* A protected-mode I/O instruction has just trapped through the kernel: count it, and move its
 * site to the fast path once it has proved busy.
 */
VOID PmFastNoteTrap(volatile BYTE *tib);

/* DpmiEnterProtectedMode, serving fast exits on the way: returns when the guest stops for
 * anything else, or when the caller's loop is due a turn.
 */
VOID PmFastRun(volatile BYTE *tib);

/* Is the CPU thread, stopped at this protected-mode EIP, half way out through a stub? Its
 * registers are then neither the guest's nor saved, so nothing may be injected.
 */
BOOL PmFastIsExiting(DWORD eip);

PSTR PmFastReport(PSTR cursor);

#endif /* NTVDMEX_HOST_PM_FAST_H */

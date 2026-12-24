/* NTVDMEX -- An NTVDM replacement for Microsoft Windows
 *
 * The protected-mode I/O fast path (#427): a trial, off unless cfg\pmfastio.flag exists.
 *
 * A port write from a DPMI client stops the CPU, the kernel saves the guest into the VDM_TIB and
 * the host's loop serves it. Doom's -timedemo demo1 does that 2,463,467 times for the VGA map mask
 * alone. Everything but the plane remap cost 5.0 us a write on XP and 10.4 us on Windows 7, same
 * machine (runs/w7-perf-20261223), and two instructions make 90% of the writes.
 *
 * So a site that proves busy is changed to jump to a stub which does the kernel's part itself:
 * save the guest into the VDM_TIB as an I/O event and return from DpmiEnterProtectedMode
 * (DpmiFastExit, dpmi_enter.S). The OUT is then served by the same code as before.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 Matthew Layton
 */

#include "host_pm_fast.h"
#include "host_state.h"
#include "main.h"
#include "host_dpmi.h"
#include "host_io.h"
#include "host_video.h"
#include "pm_fast_io.h"

#define PM_FAST_FLAG        CFG_("pmfastio.flag")
#define PM_FAST_SITES       16
#define PM_FAST_THRESHOLD   64u     /* Traps before a site is worth changing */
#define PM_FAST_PAGE_BYTES  4096u

/* Fast exits served before the caller's loop gets a turn: it delivers interrupts, pauses and
 * the CPU speed setting. At a few microseconds an exit this is well under a timer tick.
 */
#define PM_FAST_BURST       32

typedef struct
{
    DWORD Linear;               /* Of the OUT */
    DWORD Traps;
    BOOL  IsPatched;
} PM_FAST_SITE;

/* Shared with the stubs and dpmi_enter.S. */
WORD           g_PmFastHostDs;
DWORD          g_PmFastGuestDs;
DWORD          g_PmFastGuestEip;
volatile BYTE *g_PmFastTib;
volatile DWORD g_PmFastExitTaken;

extern VOID DpmiFastExit(VOID);
extern VOID DpmiFastExitEnd(VOID);

BOOL g_PmFastOn;
static BYTE *g_PmFastStubs;
static PM_FAST_SITE g_PmFastSite[PM_FAST_SITES];
static INT g_PmFastSiteCount;
static DWORD g_PmFastExits;
static DWORD g_PmFastRefused;       /* Busy sites whose selectors do not suit the stub */

VOID PmFastInitialize(volatile BYTE *tib)
{
    WORD dataSelector;

    g_PmFastOn = FALSE;

    if (GetFileAttributesA(PM_FAST_FLAG) == INVALID_FILE_ATTRIBUTES)
        return;

    if (!g_PmFastStubs)
        g_PmFastStubs = VirtualAlloc(NULL, PM_FAST_PAGE_BYTES, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);

    if (!g_PmFastStubs)
        return;

    __asm__ volatile("movw %%ds, %0" : "=r"(dataSelector));
    g_PmFastHostDs = dataSelector;
    g_PmFastTib = tib;
    g_PmFastOn = TRUE;
}

/* Does the selector reach the stubs, the common exit and the word the stub reads, and may it be
 * read through? Asked of the CPU: the LDT shadow holds some limits in bytes and some as the
 * descriptor's raw 20 bits, and a flat client's real limit is not 4 GB (XP refused every site
 * when this asked for that).
 */
static BOOL PmFastCanReachHost(WORD selector)
{
    DWORD highest = (DWORD)(ULONG_PTR)g_PmFastStubs + PM_FAST_PAGE_BYTES;
    DWORD limit = 0;
    BYTE isReadable = 0;

    if (highest < (DWORD)(ULONG_PTR)DpmiFastExitEnd)
        highest = (DWORD)(ULONG_PTR)DpmiFastExitEnd;

    if (highest < (DWORD)(ULONG_PTR)(&g_PmFastHostDs + 1))
        highest = (DWORD)(ULONG_PTR)(&g_PmFastHostDs + 1);

    __asm__ volatile("lsll %1, %0" : "+r"(limit) : "r"((DWORD)selector) : "cc");
    __asm__ volatile("verr %1\n\tsetz %0" : "=q"(isReadable) : "r"(selector) : "cc");
    return limit >= highest && isReadable;
}

static VOID PmFastPatch(INT siteIndex)
{
    PM_FAST_ADDRESSES addresses;
    DWORD outLinear = g_PmFastSite[siteIndex].Linear;
    DWORD jumpLinear = outLinear - PM_FAST_MOV_SIZE;
    BYTE *stub = g_PmFastStubs + (UINT)siteIndex * PM_FAST_STUB_SIZE;

    addresses.HostDataSelector = (DWORD)(ULONG_PTR)&g_PmFastHostDs;
    addresses.GuestDataSelector = (DWORD)(ULONG_PTR)&g_PmFastGuestDs;
    addresses.GuestEip = (DWORD)(ULONG_PTR)&g_PmFastGuestEip;
    addresses.CommonExit = (DWORD)(ULONG_PTR)DpmiFastExit;

    /* The stub first, then the way into it. This is the guest's own thread, stopped at the OUT. */
    PmFastPutStub(stub, (DWORD)(ULONG_PTR)stub, outLinear, &addresses);
    PmFastPutJump((BYTE *)(ULONG_PTR)jumpLinear, jumpLinear, (DWORD)(ULONG_PTR)stub);
    FlushInstructionCache(GetCurrentProcess(), NULL, 0);
    g_PmFastSite[siteIndex].IsPatched = TRUE;
}

VOID PmFastNoteTrap(volatile BYTE *tib)
{
    WORD codeSelector = (WORD)VDM_REG16(tib, VTIB_CS);
    DWORD eip = VDM_REG(tib, VTIB_EIP);
    INT siteIndex;

    /* A flat 32-bit client only: the stub addresses the host's memory through the guest's CS. */
    if (!DpmiSelectorIs32(codeSelector) || DpmiSelectorBase(codeSelector) != 0
        || (eip & (PM_FAST_PAGE_BYTES - 1)) < PM_FAST_MOV_SIZE
        || !PmFastSiteMatches((const volatile BYTE *)(ULONG_PTR)(eip - PM_FAST_MOV_SIZE)))
        return;

    for (siteIndex = 0; siteIndex < g_PmFastSiteCount; ++siteIndex)
        if (g_PmFastSite[siteIndex].Linear == eip)
            break;

    if (siteIndex == g_PmFastSiteCount)
    {
        if (g_PmFastSiteCount == PM_FAST_SITES)
            return;

        g_PmFastSite[siteIndex].Linear = eip;
        ++g_PmFastSiteCount;
    }

    if (++g_PmFastSite[siteIndex].Traps < PM_FAST_THRESHOLD)
        return;

    if (!PmFastCanReachHost(codeSelector))
    {
        ++g_PmFastRefused;
        return;
    }

    PmFastPatch(siteIndex);
}

VOID PmFastRun(volatile BYTE *tib)
{
    INT served;

    for (served = 0; ; ++served)
    {
        INT isServed;

        g_PmFastExitTaken = 0;
        DpmiEnterProtectedMode(tib);

        if (!g_PmFastExitTaken)
            return;                     /* The kernel stopped it, or it never went in */

        ++g_PmFastExits;

        if (served >= PM_FAST_BURST)
            return;                     /* Not served: the caller finds an ordinary I/O event */

        InterlockedExchange(&g_InExec, 0);      /* Host code from here: not to be injected into */
        HOST_LOCK();
        isServed = HostTryIoPm(tib, &g_Bus);
        HOST_UNLOCK();

        if (isServed && ModeYPmNeedsInterp())
            ModeYPmRun(tib);

        if (!DpmiSelectorIs32((WORD)VDM_REG16(tib, VTIB_SS)))
            VDM_REG(tib, VTIB_ESP) &= WORD_MASK_U;

        InterlockedExchange(&g_InExec, 1);

        if (!isServed)
            return;
    }
}

BOOL PmFastIsExiting(DWORD eip)
{
    DWORD stubs = (DWORD)(ULONG_PTR)g_PmFastStubs;

    return g_PmFastOn
        && ((eip >= stubs && eip < stubs + PM_FAST_PAGE_BYTES)
            || (eip >= (DWORD)(ULONG_PTR)DpmiFastExit && eip < (DWORD)(ULONG_PTR)DpmiFastExitEnd));
}

PSTR PmFastReport(PSTR cursor)
{
    INT siteIndex;

    cursor = LogPut(cursor, "STAGE2: PMFASTIO "); cursor = LogPut(cursor, g_PmFastOn ? "on" : "off");
    cursor = LogPut(cursor, " exits="); cursor = LogDecimal(cursor, g_PmFastExits);
    cursor = LogPut(cursor, " refused="); cursor = LogDecimal(cursor, g_PmFastRefused);

    for (siteIndex = 0; siteIndex < g_PmFastSiteCount; ++siteIndex)
    {
        cursor = LogPut(cursor, " 0x"); cursor = LogHex(cursor, g_PmFastSite[siteIndex].Linear);
        cursor = LogPut(cursor, g_PmFastSite[siteIndex].IsPatched ? "=fast/" : "=traps/");
        cursor = LogDecimal(cursor, g_PmFastSite[siteIndex].Traps);
    }

    return LogPut(cursor, "\r\n");
}

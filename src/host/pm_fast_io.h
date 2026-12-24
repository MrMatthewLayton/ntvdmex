/* NTVDMEX -- An NTVDM replacement for Microsoft Windows
 *
 * The machine code of the protected-mode I/O fast path (#427): which guest instructions it may
 * replace, and the bytes it writes. host_pm_fast.c runs it; see there for why.
 *
 * Only this pair is ever touched:
 *     BA C5 03 00 00   mov edx, 3C5h
 *     EE               out dx, al
 * The mov becomes a jump of the same length and the OUT stays where it is, so a branch straight
 * to the OUT still traps and is served the ordinary way. EDX is known at that point, which gives
 * the exit stub a free register: it needs no guest stack and no writable guest segment.
 *
 * Pure arithmetic with no Win32, for tests/unit/pm_fast_io_test.c.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 Matthew Layton
 */

#ifndef NTVDMEX_PM_FAST_IO_H
#define NTVDMEX_PM_FAST_IO_H

#include "../ntvdmex_types.h"

#define PM_FAST_MOV_SIZE        5u      /* Mov edx, imm32 -- and the jmp rel32 that replaces it */
#define PM_FAST_SITE_SIZE       6u      /* ...with the OUT */
#define PM_FAST_STUB_SIZE       32u     /* One stub's slot; the code is 30 bytes */
#define PM_FAST_STUB_CODE_SIZE  30u
#define PM_FAST_JUMP_OPCODE     0xE9

/* Where a stub finds and leaves things: linear addresses, all in the host's own data and code. */
typedef struct
{
    DWORD HostDataSelector;     /* WORD: the selector to load into DS */
    DWORD GuestDataSelector;    /* DWORD: receives the guest's DS */
    DWORD GuestEip;             /* DWORD: receives the address of the OUT */
    DWORD CommonExit;           /* DpmiFastExit (dpmi_enter.S) */
} PM_FAST_ADDRESSES;

/* TRUE when code (PM_FAST_SITE_SIZE bytes) is the pair above. */
static inline BOOL PmFastSiteMatches(const volatile BYTE *code)
{
    static const BYTE pattern[PM_FAST_SITE_SIZE] = { 0xBA, 0xC5, 0x03, 0x00, 0x00, 0xEE };
    UINT index;

    for (index = 0; index < PM_FAST_SITE_SIZE; ++index)
        if (code[index] != pattern[index])
            return FALSE;

    return TRUE;
}

static inline BYTE *PmFastPutDword(BYTE *out, DWORD value)
{
    UINT index;

    for (index = 0; index < sizeof(DWORD); ++index)
        *out++ = (BYTE)(value >> (index * 8u));

    return out;
}

/* jmp rel32 at linear address `from`, landing on `to`. */
static inline BYTE *PmFastPutJump(BYTE *out, DWORD from, DWORD to)
{
    *out++ = PM_FAST_JUMP_OPCODE;
    return PmFastPutDword(out, to - (from + PM_FAST_MOV_SIZE));
}

/* Writes the stub that will run at stubLinear for the OUT at outLinear. Returns its size. */
static inline UINT PmFastPutStub(
    BYTE *stub,
    DWORD stubLinear,
    DWORD outLinear,
    const PM_FAST_ADDRESSES *addresses)
{
    BYTE *out = stub;

    *out++ = 0x8C;
    *out++ = 0xDA;                       /* mov edx, ds */
    *out++ = 0x2E;
    *out++ = 0x8E;
    *out++ = 0x1D;        /* mov ds, cs:[HostDataSelector] */
    out = PmFastPutDword(out, addresses->HostDataSelector);
    *out++ = 0x89;
    *out++ = 0x15;                       /* mov [GuestDataSelector], edx */
    out = PmFastPutDword(out, addresses->GuestDataSelector);
    *out++ = 0xC7;
    *out++ = 0x05;                       /* mov dword [GuestEip], outLinear */
    out = PmFastPutDword(out, addresses->GuestEip);
    out = PmFastPutDword(out, outLinear);
    out = PmFastPutJump(out, stubLinear + (DWORD)(out - stub), addresses->CommonExit);
    return (UINT)(out - stub);
}

#endif /* NTVDMEX_PM_FAST_IO_H */

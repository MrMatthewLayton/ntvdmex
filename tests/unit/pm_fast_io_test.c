/* NTVDMEX -- An NTVDM replacement for Microsoft Windows
 *
 * Off-VM battery for the protected-mode I/O fast path's machine code (pm_fast_io.h). (#427)
 *
 * These bytes are written into a running game, so a wrong one is a crash. This pins which
 * instructions may be replaced and every byte that replaces them.
 *
 *
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 Matthew Layton
 */

#include <stdio.h>
#include <string.h>
#include "../../src/host/pm_fast_io.h"
#define CHECK(condition,message) do{ g_Total++; if(condition){printf("  PASS  %s\n",(message));} \
    else{printf("  FAIL  %s\n",(message)); g_Failures++;} }while(0)

static INT g_Total = 0;
static INT g_Failures = 0;

static DWORD ReadDword(const BYTE *bytes)
{
    return (DWORD)bytes[0] | ((DWORD)bytes[1] << 8) | ((DWORD)bytes[2] << 16) | ((DWORD)bytes[3] << 24);
}

INT main(VOID)
{
    static const BYTE site[] = { 0xBA, 0xC5, 0x03, 0x00, 0x00, 0xEE };
    static const BYTE expected[] =
    {
        0x8C, 0xDA,
        0x2E, 0x8E, 0x1D, 0x44, 0x33, 0x22, 0x11,
        0x89, 0x15, 0x88, 0x77, 0x66, 0x55,
        0xC7, 0x05, 0xCC, 0xBB, 0xAA, 0x99, 0x66, 0xBD, 0xEB, 0x04
    };
    PM_FAST_ADDRESSES addresses = { 0x11223344u, 0x55667788u, 0x99AABBCCu, 0x00401000u };
    BYTE buffer[PM_FAST_STUB_SIZE];
    BYTE changed[PM_FAST_SITE_SIZE];
    UINT index;
    UINT size;
    BOOL isAnyAccepted = FALSE;

    printf("pm_fast_io_test: the fast path's machine code\n");

    CHECK(PmFastSiteMatches(site), "mov edx,3C5h / out dx,al is accepted");

    for (index = 0; index < PM_FAST_SITE_SIZE; ++index)
    {
        memcpy(changed, site, sizeof changed);
        changed[index] ^= 1;
        isAnyAccepted = isAnyAccepted || PmFastSiteMatches(changed);
    }

    CHECK(!isAnyAccepted, "a change in any one of its bytes is refused");

    memcpy(changed, site, sizeof changed);
    PmFastPutJump(changed, 0x04EBBD61u, 0x00500000u);
    CHECK(!PmFastSiteMatches(changed), "a site already changed is refused");
    CHECK(changed[0] == 0xE9 && 0x04EBBD61u + 5u + ReadDword(changed + 1) == 0x00500000u, "a backward jump lands on its target");
    CHECK(changed[5] == 0xEE, "the OUT itself is left in place");
    PmFastPutJump(changed, 0x00500000u, 0x7FFE0000u);
    CHECK(0x00500000u + 5u + ReadDword(changed + 1) == 0x7FFE0000u, "a forward jump lands on its target");

    memset(buffer, 0xCC, sizeof buffer);
    size = PmFastPutStub(buffer, 0x02000040u, 0x04EBBD66u, &addresses);
    CHECK(size == PM_FAST_STUB_CODE_SIZE && size <= PM_FAST_STUB_SIZE, "a stub fits its slot");
    CHECK(memcmp(buffer, expected, sizeof expected) == 0, "it saves DS, loads the host's and records the OUT");
    CHECK(buffer[25] == 0xE9 && 0x02000040u + 30u + ReadDword(buffer + 26) == 0x00401000u, "it ends in a jump to the common exit");
    CHECK(buffer[30] == 0xCC && buffer[31] == 0xCC, "nothing is written past its end");

    printf("== %d checks, %d failed\n", g_Total, g_Failures);
    return g_Failures ? 1 : 0;
}

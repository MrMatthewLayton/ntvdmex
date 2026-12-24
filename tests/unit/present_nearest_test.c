/* NTVDMEX -- An NTVDM replacement for Microsoft Windows
 *
 * Off-VM battery for exact-pixel stretching (present_nearest.h). (#427)
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 Matthew Layton
 */

#include <stdio.h>
#include "../../src/vdd/present_nearest.h"
#define CHECK(condition,message) do{ g_Total++; if(condition){printf("  PASS  %s\n",(message));} \
    else{printf("  FAIL  %s\n",(message)); g_Failures++;} }while(0)

static INT g_Total = 0;
static INT g_Failures = 0;

INT main(VOID)
{
    static UINT columns[PRESENT_NEAREST_MAX_WIDTH];
    static const BYTE indexed[] = { 2, 0, 1 };
    static const UINT32 colours[] = { 0x00112233u, 0x00445566u, 0x00778899u };
    static const UINT32 direct[] = { 0x00000001u, 0x00000002u, 0x00000003u };
    UINT32 out[7];
    UINT counts[320];
    UINT index;
    BOOL isWhole = TRUE;
    BOOL isEven = TRUE;
    BOOL isMirrored = TRUE;

    printf("present_nearest_test: exact-pixel stretching\n");

    PresentNearestColumns(columns, 1600, 320);

    for (index = 0; index < 1600; index++)
        if (columns[index] != index / 5)
            isWhole = FALSE;

    CHECK(isWhole, "320 to 1600: every pixel is exactly five wide");

    PresentNearestColumns(columns, 1680, 320);

    for (index = 0; index < 320; index++)
        counts[index] = 0;

    for (index = 0; index < 1680; index++)
        if (columns[index] < 320)
            counts[columns[index]]++;

    for (index = 0; index < 320; index++)
        if (counts[index] != 5 && counts[index] != 6)
            isEven = FALSE;

    CHECK(isEven, "320 to 1680: every pixel is five or six wide, none lost");
    CHECK(columns[0] == 0 && columns[1679] == 319, "the edges are the frame's own edges");

    PresentNearestColumns(columns, 7, 3);

    for (index = 0; index < 7; index++)
        if (columns[index] != 2 - columns[6 - index])
            isMirrored = FALSE;

    CHECK(isMirrored, "an uneven stretch is the same from both sides");

    out[6] = 0xDEADBEEFu;
    PresentNearestColumns(columns, 6, 3);
    PresentNearestRowIndexed(out, indexed, colours, columns, 6);
    CHECK(out[0] == colours[2] && out[1] == colours[2] && out[2] == colours[0] && out[3] == colours[0]
          && out[4] == colours[1] && out[5] == colours[1], "an indexed row takes its colours from the palette");
    PresentNearestRowDirect(out, direct, columns, 6);
    CHECK(out[0] == 1 && out[1] == 1 && out[2] == 2 && out[3] == 2 && out[4] == 3 && out[5] == 3, "a direct row is copied as it is");
    CHECK(out[6] == 0xDEADBEEFu, "nothing is written past the row's end");
    CHECK(PresentNearestIndex(PRESENT_NEAREST_MAX_WIDTH - 1, PRESENT_NEAREST_MAX_WIDTH, 1280) == 1279, "the widest picture stays inside its source");

    printf("== %d checks, %d failed\n", g_Total, g_Failures);
    return g_Failures ? 1 : 0;
}

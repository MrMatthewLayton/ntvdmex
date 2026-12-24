/* NTVDMEX -- An NTVDM replacement for Microsoft Windows
 *
 * Exact-pixel stretching in system memory, one row at a time (#427).
 *
 * Windows 7 takes about 10 ms of processor time to put a 1680x1050 picture on a DirectDraw surface
 * through GDI, and 1.3 ms to have it written there directly (measured on the test machine). These are
 * the parts of the direct write that need no DirectDraw, for tests/unit/present_nearest_test.c.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 Matthew Layton
 */

#ifndef NTVDMEX_PRESENT_NEAREST_H
#define NTVDMEX_PRESENT_NEAREST_H

#include "../ntvdmex_types.h"

#define PRESENT_NEAREST_MAX_WIDTH   4096    /* The widest picture written this way */

/* The source index under the centre of a destination pixel. */
static inline UINT PresentNearestIndex(UINT destination, UINT destinationSize, UINT sourceSize)
{
    return (UINT)(((2ull * destination + 1u) * sourceSize) / (2ull * destinationSize));
}

static inline VOID PresentNearestColumns(UINT *columns, UINT destinationWidth, UINT sourceWidth)
{
    UINT column;

    for (column = 0; column < destinationWidth; column++)
        columns[column] = PresentNearestIndex(column, destinationWidth, sourceWidth);
}

static inline VOID PresentNearestRowIndexed(
    UINT32 *out,
    const BYTE *source,
    const UINT32 *colours,
    const UINT *columns,
    UINT destinationWidth)
{
    UINT column;

    for (column = 0; column < destinationWidth; column++)
        out[column] = colours[source[columns[column]]];
}

static inline VOID PresentNearestRowDirect(
    UINT32 *out,
    const UINT32 *source,
    const UINT *columns,
    UINT destinationWidth)
{
    UINT column;

    for (column = 0; column < destinationWidth; column++)
        out[column] = source[columns[column]];
}

#endif /* NTVDMEX_PRESENT_NEAREST_H */

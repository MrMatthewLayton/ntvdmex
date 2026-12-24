/* NTVDMEX -- An NTVDM replacement for Microsoft Windows
 *
 * Which keys the guest has been told are down, so that all of them can be released when the window
 * loses the focus (#428). Pure: tests/unit/key_held_test.c runs it off the machine.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 Matthew Layton
 */

#ifndef NTVDMEX_KEY_HELD_H
#define NTVDMEX_KEY_HELD_H

#include "../ntvdmex_types.h"

#define KEY_HELD_SCAN_CODES     128u                        /* A make code is seven bits... */
#define KEY_HELD_KEYS           (2u * KEY_HELD_SCAN_CODES)  /* ...plain, then E0-prefixed */
#define KEY_HELD_NONE           (-1)
#define KEY_HELD_BITS_PER_BYTE  8u

typedef struct _KEY_HELD
{
    BYTE Bits[KEY_HELD_KEYS / KEY_HELD_BITS_PER_BYTE];
} KEY_HELD, *PKEY_HELD;

typedef const KEY_HELD *PCKEY_HELD;

static inline VOID KeyHeldNote(PKEY_HELD held, BYTE scanCode, BOOL isExtended, BOOL isDown)
{
    UINT key = (scanCode & (KEY_HELD_SCAN_CODES - 1u)) + (isExtended ? KEY_HELD_SCAN_CODES : 0u);
    BYTE bit = (BYTE)(1u << (key % KEY_HELD_BITS_PER_BYTE));

    if (isDown)
        held->Bits[key / KEY_HELD_BITS_PER_BYTE] |= bit;
    else
        held->Bits[key / KEY_HELD_BITS_PER_BYTE] &= (BYTE)~bit;
}

/* The first key held at or after this index, or KEY_HELD_NONE. An index of KEY_HELD_SCAN_CODES or more
 * is an E0-prefixed key.
 */
static inline INT KeyHeldNext(PCKEY_HELD held, UINT key)
{
    for (; key < KEY_HELD_KEYS; key++)
        if (held->Bits[key / KEY_HELD_BITS_PER_BYTE] & (1u << (key % KEY_HELD_BITS_PER_BYTE)))
            return (INT)key;

    return KEY_HELD_NONE;
}

#endif /* NTVDMEX_KEY_HELD_H */

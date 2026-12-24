/* NTVDMEX -- An NTVDM replacement for Microsoft Windows
 *
 * Off-VM battery for the keys held down (key_held.h). (#428)
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 Matthew Layton
 */

#include <stdio.h>
#include "../../src/host/key_held.h"
#define CHECK(condition,message) do{ g_Total++; if(condition){printf("  PASS  %s\n",(message));} \
    else{printf("  FAIL  %s\n",(message)); g_Failures++;} }while(0)

static INT g_Total = 0;
static INT g_Failures = 0;

INT main(VOID)
{
    KEY_HELD held = { { 0 } };

    printf("key_held_test: which keys are down\n");

    CHECK(KeyHeldNext(&held, 0) == KEY_HELD_NONE, "nothing held at first");

    KeyHeldNote(&held, 0x50, TRUE, TRUE);
    CHECK(KeyHeldNext(&held, 0) == 128 + 0x50, "grey Down is held, as an extended key");

    KeyHeldNote(&held, 0x50, FALSE, FALSE);
    CHECK(KeyHeldNext(&held, 0) == 128 + 0x50, "releasing keypad 2 does not release grey Down");

    KeyHeldNote(&held, 0x2A, FALSE, TRUE);
    CHECK(KeyHeldNext(&held, 0) == 0x2A && KeyHeldNext(&held, 0x2B) == 128 + 0x50, "Shift and Down are both found");

    KeyHeldNote(&held, 0x50, TRUE, TRUE);
    KeyHeldNote(&held, 0x50, TRUE, FALSE);
    KeyHeldNote(&held, 0x2A, FALSE, FALSE);
    CHECK(KeyHeldNext(&held, 0) == KEY_HELD_NONE, "one release is enough, however many makes");

    KeyHeldNote(&held, 0x00, FALSE, TRUE);
    KeyHeldNote(&held, 0x7F, TRUE, TRUE);
    CHECK(KeyHeldNext(&held, 0) == 0 && KeyHeldNext(&held, 1) == 255 && KeyHeldNext(&held, 256) == KEY_HELD_NONE,
          "the first and last codes, and the end");

    printf("  %d checks, %d failed\n", g_Total, g_Failures);
    return g_Failures ? 1 : 0;
}

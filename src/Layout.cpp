/*---------------------------------------------------------*\
| Layout.cpp                                                |
|                                                           |
|   Hardware indices match the wired Hi75C Pro layout in    |
|   OpenRGB (SinowealthKeyboard10cDevices.cpp). Unused      |
|   indices 6, 23, 29, 41, 47, 71, 75, 76 and 84 are left   |
|   out: some of them drive indicator or knob LEDs.         |
|                                                           |
|   Grid columns follow the physical position of each key   |
|   (the board is 16 units wide), so that effects and       |
|   screen sampling line up with what is under the hand.    |
|                                                           |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#include "Layout.h"

namespace hi75c
{

const std::array<Key, KEY_COUNT> KEYS =
{{
    {  0,  0, "Key: Escape"        }, { 12,  2, "Key: F1"            }, { 18,  3, "Key: F2"            },
    { 24,  4, "Key: F3"            }, { 30,  5, "Key: F4"            }, { 36,  6, "Key: F5"            },
    { 42,  7, "Key: F6"            }, { 48,  8, "Key: F7"            }, { 54,  9, "Key: F8"            },
    { 60, 11, "Key: F9"            }, { 66, 12, "Key: F10"           }, { 72, 13, "Key: F11"           },
    { 78, 14, "Key: F12"           },

    {  1,  0, "Key: `"             }, {  7,  1, "Key: 1"             }, { 13,  2, "Key: 2"             },
    { 19,  3, "Key: 3"             }, { 25,  4, "Key: 4"             }, { 31,  5, "Key: 5"             },
    { 37,  6, "Key: 6"             }, { 43,  7, "Key: 7"             }, { 49,  8, "Key: 8"             },
    { 55,  9, "Key: 9"             }, { 61, 10, "Key: 0"             }, { 67, 11, "Key: -"             },
    { 73, 12, "Key: ="             }, { 79, 13, "Key: Backspace"     }, { 85, 15, "Key: Delete"        },

    {  2,  0, "Key: Tab"           }, {  8,  1, "Key: Q"             }, { 14,  2, "Key: W"             },
    { 20,  3, "Key: E"             }, { 26,  4, "Key: R"             }, { 32,  5, "Key: T"             },
    { 38,  6, "Key: Y"             }, { 44,  7, "Key: U"             }, { 50,  8, "Key: I"             },
    { 56,  9, "Key: O"             }, { 62, 10, "Key: P"             }, { 68, 11, "Key: ["             },
    { 74, 12, "Key: ]"             }, { 80, 13, "Key: \\ (ANSI)"     }, { 86, 15, "Key: End"           },

    {  3,  0, "Key: Caps Lock"     }, {  9,  1, "Key: A"             }, { 15,  2, "Key: S"             },
    { 21,  3, "Key: D"             }, { 27,  4, "Key: F"             }, { 33,  5, "Key: G"             },
    { 39,  6, "Key: H"             }, { 45,  7, "Key: J"             }, { 51,  8, "Key: K"             },
    { 57,  9, "Key: L"             }, { 63, 10, "Key: ;"             }, { 69, 11, "Key: '"             },
    { 81, 13, "Key: Enter"         }, { 87, 15, "Key: Page Up"       },

    {  4,  0, "Key: Left Shift"    }, { 10,  2, "Key: Z"             }, { 16,  3, "Key: X"             },
    { 22,  4, "Key: C"             }, { 28,  5, "Key: V"             }, { 34,  6, "Key: B"             },
    { 40,  7, "Key: N"             }, { 46,  8, "Key: M"             }, { 52,  9, "Key: ,"             },
    { 58, 10, "Key: ."             }, { 64, 11, "Key: /"             }, { 70, 12, "Key: Right Shift"   },
    { 82, 14, "Key: Up Arrow"      }, { 88, 15, "Key: Page Down"     },

    {  5,  0, "Key: Left Control"  }, { 11,  1, "Key: Left Windows"  }, { 17,  2, "Key: Left Alt"      },
    { 35,  6, "Key: Space"         }, { 53, 10, "Key: Right Alt"     }, { 59, 11, "Key: Right Fn"      },
    { 65, 12, "Key: Right Control" }, { 77, 13, "Key: Left Arrow"    }, { 83, 14, "Key: Down Arrow"    },
    { 89, 15, "Key: Right Arrow"   },
}};

std::vector<unsigned int> BuildMatrixMap()
{
    std::vector<unsigned int> map(MATRIX_HEIGHT * MATRIX_WIDTH, MATRIX_EMPTY);

    for(unsigned int led = 0; led < KEY_COUNT; led++)
    {
        map[KEYS[led].Row() * MATRIX_WIDTH + KEYS[led].column] = led;
    }

    return(map);
}

}

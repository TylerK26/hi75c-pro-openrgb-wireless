/*---------------------------------------------------------*\
| Layout.h                                                  |
|                                                           |
|   The 81 lit keys of the Hi75C Pro: hardware index,       |
|   OpenRGB LED name and position on a 6 x 16 grid.         |
|                                                           |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace hi75c
{
    constexpr unsigned int KEY_COUNT     = 81;
    constexpr unsigned int MATRIX_HEIGHT = 6;
    constexpr unsigned int MATRIX_WIDTH  = 16;
    constexpr unsigned int MATRIX_EMPTY  = 0xFFFFFFFF;

    struct Key
    {
        uint8_t     index;      /* hardware index, column * 6 + row      */
        uint8_t     column;     /* grid column, about one key unit wide  */
        const char* name;       /* row is index % 6                      */

        unsigned int Row() const { return(index % 6); }
    };

    /* Ordered by row, then left to right. LED n in OpenRGB is KEYS[n]. */
    extern const std::array<Key, KEY_COUNT> KEYS;

    std::vector<unsigned int> BuildMatrixMap();
}

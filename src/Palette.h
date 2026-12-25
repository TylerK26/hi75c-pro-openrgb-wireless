/*---------------------------------------------------------*\
| Palette.h                                                 |
|                                                           |
|   Groups a frame by color, reducing the number of colors  |
|   when the frame would not fit the radio link otherwise.  |
|                                                           |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#pragma once

#include "Layout.h"
#include "Protocol.h"

#include <array>
#include <vector>

namespace hi75c
{
    typedef std::array<Color, KEY_COUNT> Frame;     /* one color per entry in KEYS */

    /*-----------------------------------------------------*\
    | Most colors a full frame can use within a number of   |
    | packets: every key costs one byte, every color four.  |
    \*-----------------------------------------------------*/
    constexpr unsigned int MaxColorsForPackets(unsigned int packets)
    {
        return((packets * PAYLOAD_LEN > KEY_COUNT + 4) ? (unsigned int)((packets * PAYLOAD_LEN - KEY_COUNT) / 4) : 1);
    }

    class PaletteReducer
    {
    public:
        /*-------------------------------------------------*\
        | Frames with at most max_colors colors are kept    |
        | exact. Others are clustered, starting from the    |
        | previous frame's palette when that is still a     |
        | good fit so that keys do not hop between          |
        | neighboring colors in slow gradients.             |
        \*-------------------------------------------------*/
        std::vector<ColorGroup> Reduce(const Frame& frame, unsigned int max_colors);

    private:
        std::vector<Color> previous;
    };
}

/*---------------------------------------------------------*\
| Protocol.h                                                |
|                                                           |
|   Packet format of the 2.4 GHz dongle (3554:FA09) used by |
|   the LEOBOG Hi75C Pro. Pure functions, no I/O.           |
|                                                           |
|   [0]      0x13  report ID                                |
|   [1]      command                                        |
|   [2]      packets in this message                        |
|   [3]      packet index, from 0                           |
|   [4]      mode | payload length  (0x10 per-key,          |
|                                    0x20 solid color)      |
|   [5..18]  payload, zero padded                           |
|   [19]     sum of bytes 0..18, low 8 bits                 |
|                                                           |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace hi75c
{
    constexpr std::size_t PACKET_LEN  = 20;
    constexpr std::size_t PAYLOAD_LEN = 14;

    constexpr uint8_t REPORT_ID       = 0x13;

    constexpr uint8_t CMD_MODEL       = 0x05;
    constexpr uint8_t CMD_LINK        = 0x07;
    constexpr uint8_t CMD_STATUS      = 0x0A;   /* input only, unsolicited */
    constexpr uint8_t CMD_LIVE_COLOR  = 0x88;

    constexpr uint8_t MODEL_HI75C_PRO = 0xA3;

    /* Offsets into input reports */
    constexpr std::size_t REPLY_LINK  = 5;
    constexpr std::size_t REPLY_MODEL = 10;

    typedef std::array<uint8_t, PACKET_LEN> Packet;

    struct Color
    {
        uint8_t r = 0;
        uint8_t g = 0;
        uint8_t b = 0;

        bool operator==(const Color& o) const { return(r == o.r && g == o.g && b == o.b); }
        bool operator!=(const Color& o) const { return(!(*this == o)); }
    };

    /* Keys that share one color. Keys are hardware indices. */
    struct ColorGroup
    {
        Color                color;
        std::vector<uint8_t> keys;
    };

    uint8_t             Checksum(const Packet& packet);

    /*-----------------------------------------------------*\
    | The only packets that may ever reach the dongle.      |
    | Settings writes over this link are reported to brick  |
    | this keyboard family, so anything that is not a live  |
    | color, or an empty model / link query, is refused.    |
    \*-----------------------------------------------------*/
    bool                IsAllowed(const Packet& packet);

    Packet              BuildQuery(uint8_t command);
    Packet              BuildSolid(Color color);
    std::vector<Packet> BuildFrame(const std::vector<ColorGroup>& groups);
}

/*---------------------------------------------------------*\
| Protocol.cpp                                              |
|                                                           |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#include "Protocol.h"

#include <algorithm>

namespace hi75c
{

constexpr uint8_t MODE_PER_KEY = 0x10;
constexpr uint8_t MODE_SOLID   = 0x20;

uint8_t Checksum(const Packet& packet)
{
    unsigned int sum = 0;

    for(std::size_t i = 0; i < PACKET_LEN - 1; i++)
    {
        sum += packet[i];
    }

    return((uint8_t)(sum & 0xFF));
}

bool IsAllowed(const Packet& packet)
{
    if(packet[0] != REPORT_ID || packet[PACKET_LEN - 1] != Checksum(packet))
    {
        return(false);
    }

    switch(packet[1])
    {
        case CMD_LIVE_COLOR:
            return(true);

        /*-------------------------------------------------*\
        | Queries never carry data                          |
        \*-------------------------------------------------*/
        case CMD_MODEL:
        case CMD_LINK:
            return(packet[2] == 1 && std::all_of(packet.begin() + 3, packet.end() - 1, [](uint8_t b) { return(b == 0); }));

        default:
            return(false);
    }
}

Packet BuildQuery(uint8_t command)
{
    Packet packet{};

    packet[0]              = REPORT_ID;
    packet[1]              = command;
    packet[2]              = 1;
    packet[PACKET_LEN - 1] = Checksum(packet);

    return(packet);
}

Packet BuildSolid(Color color)
{
    Packet packet{};

    packet[0]              = REPORT_ID;
    packet[1]              = CMD_LIVE_COLOR;
    packet[2]              = 1;
    packet[4]              = MODE_SOLID | 3;
    packet[5]              = color.r;
    packet[6]              = color.g;
    packet[7]              = color.b;
    packet[PACKET_LEN - 1] = Checksum(packet);

    return(packet);
}

std::vector<Packet> BuildFrame(const std::vector<ColorGroup>& groups)
{
    std::vector<uint8_t> stream;

    for(const ColorGroup& group : groups)
    {
        stream.push_back(group.color.r);
        stream.push_back(group.color.g);
        stream.push_back(group.color.b);
        stream.push_back((uint8_t)group.keys.size());
        stream.insert(stream.end(), group.keys.begin(), group.keys.end());
    }

    const std::size_t   count = (stream.size() + PAYLOAD_LEN - 1) / PAYLOAD_LEN;
    std::vector<Packet> packets(count);

    for(std::size_t index = 0; index < count; index++)
    {
        const std::size_t offset = index * PAYLOAD_LEN;
        const std::size_t length = std::min(PAYLOAD_LEN, stream.size() - offset);
        Packet&           packet = packets[index];

        packet.fill(0);
        packet[0] = REPORT_ID;
        packet[1] = CMD_LIVE_COLOR;
        packet[2] = (uint8_t)count;
        packet[3] = (uint8_t)index;
        packet[4] = (uint8_t)(MODE_PER_KEY | length);
        std::copy_n(stream.begin() + offset, length, packet.begin() + 5);
        packet[PACKET_LEN - 1] = Checksum(packet);
    }

    return(packets);
}

}

/*---------------------------------------------------------*\
| HidrawTransport.h                                         |
|                                                           |
|   Dongle access through Linux hidraw. hidapi is avoided   |
|   on purpose: it keeps global state, and OpenRGB uses it  |
|   from its detection thread in the same process.          |
|                                                           |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#pragma once

#include "Transport.h"

#include <cstdint>
#include <vector>

namespace hi75c
{
    /*-----------------------------------------------------*\
    | True if a report descriptor has the vendor collection |
    | (usage page 0xFF02, usage 2) with 19 byte input and   |
    | output reports of ID 0x13                             |
    \*-----------------------------------------------------*/
    bool HasVendorChannel(const std::vector<uint8_t>& descriptor);

    class HidrawTransport : public Transport
    {
    public:
        HidrawTransport() {}
        explicit HidrawTransport(int fd) : fd(fd) {}    /* takes ownership, for tests */
        ~HidrawTransport() override;

        HidrawTransport(const HidrawTransport&)            = delete;
        HidrawTransport& operator=(const HidrawTransport&) = delete;

        bool        IsOpen() const override     { return(fd >= 0); }
        int         PollFd() const override     { return(fd); }
        std::string Location() const override   { return(path); }

    protected:
        OpenResult  RawOpen() override;
        void        RawClose() override;
        bool        RawWrite(const Packet& packet) override;
        ReadResult  RawRead(Packet& packet) override;

    private:
        int         fd = -1;
        std::string path;
    };
}

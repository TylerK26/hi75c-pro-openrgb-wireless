/*---------------------------------------------------------*\
| HidrawTransport.cpp                                       |
|                                                           |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#include "HidrawTransport.h"

#include <cerrno>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>

#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>

namespace hi75c
{

static const char* const DONGLE_HID_ID = "HID_ID=0003:00003554:0000FA09";

bool HasVendorChannel(const std::vector<uint8_t>& descriptor)
{
    uint32_t usage_page   = 0;
    uint32_t usage        = 0;
    uint32_t report_id    = 0;
    uint32_t report_size  = 0;
    uint32_t report_count = 0;
    bool     in_channel   = false;
    bool     has_input    = false;
    bool     has_output   = false;
    int      depth        = 0;

    for(std::size_t pos = 0; pos < descriptor.size();)
    {
        const uint8_t     prefix = descriptor[pos++];
        const std::size_t length = ((prefix & 3) == 3) ? 4 : (prefix & 3);
        uint32_t          value  = 0;

        if(pos + length > descriptor.size())
        {
            return(false);
        }

        for(std::size_t byte = 0; byte < length; byte++)
        {
            value |= (uint32_t)descriptor[pos + byte] << (8 * byte);
        }

        pos += length;

        const bool report_matches = in_channel && report_id == REPORT_ID && report_size == 8 && report_count == PACKET_LEN - 1;

        switch(prefix & 0xFC)
        {
            case 0x04: usage_page   = value; break;
            case 0x08: usage        = value; break;
            case 0x74: report_size  = value; break;
            case 0x84: report_id    = value; break;
            case 0x94: report_count = value; break;

            case 0xA0:  /* Collection */
                if(depth++ == 0)
                {
                    in_channel = (usage_page == 0xFF02 && usage == 2);
                }
                break;

            case 0xC0:  /* End Collection */
                if(--depth == 0)
                {
                    in_channel = false;
                }
                break;

            case 0x80:  /* Input */
                has_input  = has_input || report_matches;
                break;

            case 0x90:  /* Output */
                has_output = has_output || report_matches;
                break;
        }
    }

    return(has_input && has_output);
}

HidrawTransport::~HidrawTransport()
{
    HidrawTransport::RawClose();
}

OpenResult HidrawTransport::RawOpen()
{
    std::error_code error;
    OpenResult      result = OpenResult::NotFound;

    for(const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator("/sys/class/hidraw", error))
    {
        std::ifstream     uevent_file(entry.path() / "device/uevent");
        const std::string uevent((std::istreambuf_iterator<char>(uevent_file)), std::istreambuf_iterator<char>());

        if(uevent.find(DONGLE_HID_ID) == std::string::npos)
        {
            continue;
        }

        std::ifstream descriptor_file(entry.path() / "device/report_descriptor", std::ios::binary);

        if(!HasVendorChannel(std::vector<uint8_t>((std::istreambuf_iterator<char>(descriptor_file)), std::istreambuf_iterator<char>())))
        {
            continue;
        }

        const std::string node   = "/dev/" + entry.path().filename().string();
        const int         new_fd = open(node.c_str(), O_RDWR | O_NONBLOCK | O_CLOEXEC);

        if(new_fd < 0)
        {
            result = (errno == EACCES || errno == EPERM) ? OpenResult::PermissionDenied : OpenResult::Failed;
            continue;
        }

        /*-------------------------------------------------*\
        | Keep the plugin and the command line tool from    |
        | animating the keyboard at the same time           |
        \*-------------------------------------------------*/
        if(flock(new_fd, LOCK_EX | LOCK_NB) != 0)
        {
            close(new_fd);
            result = OpenResult::Busy;
            continue;
        }

        fd   = new_fd;
        path = node;

        return(OpenResult::Ok);
    }

    return(result);
}

void HidrawTransport::RawClose()
{
    if(fd >= 0)
    {
        close(fd);
        fd = -1;
    }
}

bool HidrawTransport::RawWrite(const Packet& packet)
{
    ssize_t written;

    do
    {
        written = write(fd, packet.data(), packet.size());
    }
    while(written < 0 && errno == EINTR);

    return(written == (ssize_t)packet.size());
}

Transport::ReadResult HidrawTransport::RawRead(Packet& packet)
{
    uint8_t       buffer[64];
    const ssize_t length = read(fd, buffer, sizeof(buffer));

    if(length < 0)
    {
        if(errno == EINTR)
        {
            return(ReadResult::Skipped);
        }

        return((errno == EAGAIN || errno == EWOULDBLOCK) ? ReadResult::Empty : ReadResult::IoError);
    }

    if(length == 0)
    {
        return(ReadResult::IoError);
    }

    if(length != (ssize_t)PACKET_LEN || buffer[0] != REPORT_ID)
    {
        return(ReadResult::Skipped);
    }

    std::memcpy(packet.data(), buffer, PACKET_LEN);

    return(ReadResult::Report);
}

}

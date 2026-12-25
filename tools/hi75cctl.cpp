/*---------------------------------------------------------*\
| hi75cctl.cpp                                              |
|                                                           |
|   Command line test tool for the Hi75C Pro 2.4 GHz link.  |
|   Close OpenRGB first, only one program can hold the      |
|   dongle.                                                 |
|                                                           |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#include "HidrawTransport.h"
#include "LightEngine.h"

#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>

#include <poll.h>

using namespace hi75c;
using namespace std::chrono_literals;

typedef std::chrono::steady_clock steady;

static volatile std::sig_atomic_t interrupted = 0;

static int Usage()
{
    std::fputs(
        "usage: hi75cctl <command>\n"
        "\n"
        "  info                 dongle, link and model, sends no colors\n"
        "  solid RRGGBB [SEC]   all keys, held until Ctrl-C or for SEC seconds\n"
        "  off [SEC]            same as solid 000000\n"
        "  key INDEX [RRGGBB]   one key by hardware index, rest dark, held until Ctrl-C\n"
        "  sweep [MS]           walk through all 81 keys, printing each name\n"
        "  rainbow [SEC]        animation through the same path as the plugin\n"
        "\n"
        "Protocol questions:\n"
        "  once RRGGBB          one frame without keepalive: when does the onboard effect return?\n"
        "  partial              all keys blue, then a message naming only Esc in red:\n"
        "                       do the other keys go dark or stay blue?\n",
        stderr);
    return(2);
}

static void Print(const char* label, const Packet& packet)
{
    std::printf("%s", label);

    for(uint8_t byte : packet)
    {
        std::printf(" %02x", byte);
    }

    std::printf("\n");
}

/*---------------------------------------------------------*\
| Send a query until it is answered                         |
\*---------------------------------------------------------*/
static bool Query(Transport& transport, uint8_t command, Packet& reply, bool verbose)
{
    for(int attempt = 0; attempt < 5; attempt++)
    {
        const Packet query = BuildQuery(command);

        if(verbose)
        {
            Print("  out", query);
        }

        if(transport.Send(query) != SendResult::Ok)
        {
            return(false);
        }

        const auto deadline = steady::now() + 300ms;

        while(steady::now() < deadline)
        {
            pollfd fd = { transport.PollFd(), POLLIN, 0 };
            poll(&fd, 1, 50);

            while(transport.Receive(reply))
            {
                if(verbose)
                {
                    Print("  in ", reply);
                }

                if(reply[1] == command)
                {
                    return(true);
                }
            }
        }
    }

    return(false);
}

static bool Open(Transport& transport)
{
    switch(transport.Open())
    {
        case OpenResult::Ok:               return(true);
        case OpenResult::NotFound:         std::fprintf(stderr, "%s\n", LinkStateText(LinkState::NoDongle));     break;
        case OpenResult::PermissionDenied: std::fprintf(stderr, "%s\n", LinkStateText(LinkState::NoPermission)); break;
        case OpenResult::Busy:             std::fprintf(stderr, "%s\n", LinkStateText(LinkState::DongleBusy));   break;
        case OpenResult::Failed:           std::fprintf(stderr, "%s\n", LinkStateText(LinkState::DongleError));  break;
    }

    return(false);
}

static int Info(Transport& transport)
{
    Packet reply;

    std::printf("dongle: %s\n", transport.Location().c_str());

    if(Query(transport, CMD_LINK, reply, true))
    {
        std::printf("link:   %s (byte %zu = 0x%02x)\n", reply[REPLY_LINK] ? "keyboard connected" : "no keyboard", REPLY_LINK, reply[REPLY_LINK]);
    }
    else
    {
        std::printf("link:   no answer\n");
    }

    if(!Query(transport, CMD_MODEL, reply, true))
    {
        std::printf("model:  no answer\n");
        return(1);
    }

    std::printf("model:  0x%02x (%s)\n", transport.ModelID(), transport.ModelVerified() ? "Hi75C Pro" : "NOT a Hi75C Pro, colors stay disabled");

    return(transport.ModelVerified() ? 0 : 1);
}

static bool SendAll(Transport& transport, const std::vector<Packet>& packets)
{
    for(const Packet& packet : packets)
    {
        const SendResult result = transport.Send(packet);

        if(result != SendResult::Ok)
        {
            std::fprintf(stderr, result == SendResult::Rejected ? "refused: not verified as a Hi75C Pro\n" : "dongle disconnected\n");
            return(false);
        }
    }

    return(true);
}

static std::vector<uint8_t> AllKeys(int except = -1)
{
    std::vector<uint8_t> keys;

    for(const Key& key : KEYS)
    {
        if(key.index != except)
        {
            keys.push_back(key.index);
        }
    }

    return(keys);
}

/*---------------------------------------------------------*\
| Repeat a frame every 750 ms                               |
\*---------------------------------------------------------*/
static int Hold(Transport& transport, const std::vector<Packet>& packets, double seconds)
{
    const auto start = steady::now();

    while(!interrupted && (seconds <= 0 || std::chrono::duration<double>(steady::now() - start).count() < seconds))
    {
        if(!SendAll(transport, packets))
        {
            return(1);
        }

        std::this_thread::sleep_for(750ms);
    }

    return(0);
}

static bool ParseColor(const char* text, Color& color)
{
    char*               end   = nullptr;
    const unsigned long value = std::strtoul(text, &end, 16);

    if(std::strlen(text) != 6 || *end != '\0')
    {
        std::fprintf(stderr, "not a RRGGBB color: %s\n", text);
        return(false);
    }

    color = { (uint8_t)(value >> 16), (uint8_t)(value >> 8), (uint8_t)value };
    return(true);
}

static int Rainbow(std::unique_ptr<Transport> transport, double seconds)
{
    LightEngine engine(std::move(transport), EngineConfig(),
        [](LinkState state, uint8_t, const std::string&) { std::printf("%s\n", LinkStateText(state)); });

    const auto start = steady::now();
    engine.Start();

    while(!interrupted)
    {
        const double time = std::chrono::duration<double>(steady::now() - start).count();

        if(time > seconds)
        {
            break;
        }

        Frame frame;

        for(unsigned int led = 0; led < KEY_COUNT; led++)
        {
            const double phase = 6.2832 * (KEYS[led].column / 16.0 + KEYS[led].Row() / 24.0 - time / 3.0);
            auto         wave  = [phase](double shift) { return((uint8_t)std::lround(127.5 + 127.5 * std::sin(phase + shift))); };

            frame[led] = { wave(0), wave(2.0944), wave(4.1888) };
        }

        engine.SetFrame(frame);
        std::this_thread::sleep_for(16ms);
    }

    engine.Stop();
    return(0);
}

int main(int argc, char** argv)
{
    if(argc < 2)
    {
        return(Usage());
    }

    std::signal(SIGINT, [](int) { interrupted = 1; });
    std::signal(SIGTERM, [](int) { interrupted = 1; });
    std::setvbuf(stdout, nullptr, _IOLBF, 0);

    const std::string command = argv[1];
    const char*       arg1    = (argc > 2) ? argv[2] : nullptr;
    const char*       arg2    = (argc > 3) ? argv[3] : nullptr;
    Color             color   = { 255, 255, 255 };
    int               index   = 0;

    /*-----------------------------------------------------*\
    | Check arguments before touching the dongle            |
    \*-----------------------------------------------------*/
    if(command == "solid" || command == "once")
    {
        if(arg1 == nullptr || !ParseColor(arg1, color))
        {
            return(Usage());
        }
    }
    else if(command == "key")
    {
        if(arg1 == nullptr || (arg2 != nullptr && !ParseColor(arg2, color)))
        {
            return(Usage());
        }

        index = std::atoi(arg1);

        bool known = false;

        for(const Key& key : KEYS)
        {
            if(key.index == index)
            {
                std::printf("%s\n", key.name);
                known = true;
            }
        }

        if(!known)
        {
            std::fprintf(stderr, "index %s is not one of the 81 keys\n", arg1);
            return(2);
        }
    }
    else if(command != "info" && command != "off" && command != "sweep" && command != "rainbow" && command != "partial")
    {
        return(Usage());
    }

    std::unique_ptr<Transport> transport = std::make_unique<HidrawTransport>();

    if(command == "rainbow")
    {
        return(Rainbow(std::move(transport), arg1 ? std::atof(arg1) : 20));
    }

    if(!Open(*transport))
    {
        return(1);
    }

    if(command == "info")
    {
        return(Info(*transport));
    }

    Packet reply;

    if(!Query(*transport, CMD_MODEL, reply, false) || !transport->ModelVerified())
    {
        std::fprintf(stderr, "no Hi75C Pro answered (model 0x%02x), sending nothing\n", transport->ModelID());
        return(1);
    }

    if(command == "solid" || command == "off")
    {
        const char* seconds = (command == "off") ? arg1 : arg2;

        if(command == "off")
        {
            color = {};
        }

        return(Hold(*transport, BuildFrame({ { color, AllKeys() } }), seconds ? std::atof(seconds) : 0));
    }

    if(command == "key")
    {
        return(Hold(*transport, BuildFrame({ { color, { (uint8_t)index } }, { {}, AllKeys(index) } }), 0));
    }

    if(command == "once")
    {
        return(SendAll(*transport, BuildFrame({ { color, AllKeys() } })) ? 0 : 1);
    }

    if(command == "partial")
    {
        if(Hold(*transport, BuildFrame({ { { 0, 0, 255 }, AllKeys() } }), 3) != 0)
        {
            return(1);
        }

        std::printf("now only Esc is named\n");
        return(Hold(*transport, BuildFrame({ { { 255, 0, 0 }, { 0 } } }), 5));
    }

    /* sweep */
    const int step_ms = arg1 ? std::atoi(arg1) : 400;

    for(const Key& key : KEYS)
    {
        if(interrupted)
        {
            break;
        }

        std::printf("%2d  %s\n", key.index, key.name);

        /*-------------------------------------------------*\
        | Repeat within the step: a single lost packet      |
        | would make the key look skipped                   |
        \*-------------------------------------------------*/
        const auto end = steady::now() + std::chrono::milliseconds(std::max(step_ms, 60));

        while(steady::now() < end)
        {
            if(!SendAll(*transport, BuildFrame({ { { 255, 255, 255 }, { key.index } }, { {}, AllKeys(key.index) } })))
            {
                return(1);
            }

            std::this_thread::sleep_for(60ms);
        }
    }

    return(0);
}

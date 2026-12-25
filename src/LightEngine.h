/*---------------------------------------------------------*\
| LightEngine.h                                             |
|                                                           |
|   Owns the dongle and a sender thread. SetFrame() only    |
|   stores the newest frame and returns; the thread paces   |
|   the radio link, repeats the frame so the keyboard does  |
|   not fall back to its own effect, and reconnects after   |
|   the dongle is replugged or the keyboard wakes up.       |
|                                                           |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#pragma once

#include "Palette.h"
#include "Transport.h"

#include <chrono>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

namespace hi75c
{
    enum class LinkState
    {
        NoDongle,
        NoPermission,
        DongleBusy,
        DongleError,
        WaitingForKeyboard,     /* dongle answers, keyboard off, asleep or wired */
        WrongModel,             /* another keyboard is paired to this dongle     */
        Connected,
    };

    const char* LinkStateText(LinkState state);

    struct EngineConfig
    {
        typedef std::chrono::microseconds us;

        unsigned int max_packets    = 10;           /* per frame, more stutters         */
        us           min_frame      { 40000 };      /* spacing between frame starts ... */
        us           per_packet     { 5500 };       /* ... or this much per packet      */
        us           keepalive      { 750000 };     /* repeat an unchanged frame        */
        us           confirm        { 100000 };     /* first repeats after a change:    */
        unsigned int confirm_count  = 2;            /* colors are not acknowledged and  */
                                                    /* the radio link loses some        */
        us           link_check     { 3000000 };    /* while connected                  */
        us           retry          { 1500000 };    /* while not connected              */
        us           idle_timeout   { 0 };          /* stop repeating after, 0 = never  */
    };

    class LightEngine
    {
    public:
        /*-------------------------------------------------*\
        | on_state runs on the sender thread and must not   |
        | block or call back into the engine                |
        \*-------------------------------------------------*/
        typedef std::function<void(LinkState state, uint8_t model_id, const std::string& location)> StateCallback;

        LightEngine(std::unique_ptr<Transport> transport, const EngineConfig& config, StateCallback on_state);
        ~LightEngine();

        void Start();
        void Stop();

        void SetFrame(const Frame& frame);

    private:
        typedef std::chrono::steady_clock  clock;

        void              Run();
        void              Search();
        bool              StillConnected();
        bool              Connect();
        void              SendQueries();
        void              HandleInput();
        clock::time_point SendFrame(const Frame& frame);
        void              SetState(LinkState state);
        void              Sleep(clock::time_point until);

        std::unique_ptr<Transport>  transport;
        const EngineConfig          config;
        const StateCallback         on_state;

        /* Shared with callers */
        std::mutex                  mutex;
        Frame                       pending_frame{};
        bool                        have_frame    = false;
        bool                        frame_changed = false;
        bool                        stopping      = false;
        int                         wake_fd       = -1;
        std::thread                 thread;

        /* Sender thread only */
        PaletteReducer              reducer;
        LinkState                   state           = LinkState::NoDongle;
        bool                        state_reported  = false;
        bool                        link_down       = false;
        unsigned int                missed_checks   = 0;
        clock::time_point           next_check;
    };
}

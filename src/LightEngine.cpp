/*---------------------------------------------------------*\
| LightEngine.cpp                                           |
|                                                           |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#include "LightEngine.h"

#include <algorithm>
#include <cerrno>

#include <poll.h>
#include <sys/eventfd.h>
#include <unistd.h>

namespace hi75c
{

/* Unanswered link checks before the keyboard counts as gone */
constexpr unsigned int MAX_MISSED_CHECKS = 3;

const char* LinkStateText(LinkState state)
{
    switch(state)
    {
        case LinkState::NoDongle:           return("2.4 GHz dongle not plugged in");
        case LinkState::NoPermission:       return("no permission to open the dongle, install the udev rule");
        case LinkState::DongleBusy:         return("dongle is in use by another program (hi75cctl or a second OpenRGB)");
        case LinkState::DongleError:        return("dongle could not be opened");
        case LinkState::WaitingForKeyboard: return("waiting for the keyboard (off, asleep or on cable)");
        case LinkState::WrongModel:         return("the keyboard on this dongle is not a Hi75C Pro");
        case LinkState::Connected:          return("connected");
    }

    return("");
}

LightEngine::LightEngine(std::unique_ptr<Transport> new_transport, const EngineConfig& new_config, StateCallback new_on_state)
    : transport(std::move(new_transport)), config(new_config), on_state(std::move(new_on_state))
{
    wake_fd = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
}

LightEngine::~LightEngine()
{
    Stop();

    if(wake_fd >= 0)
    {
        close(wake_fd);
    }
}

void LightEngine::Start()
{
    if(!thread.joinable())
    {
        stopping = false;
        thread   = std::thread(&LightEngine::Run, this);
    }
}

void LightEngine::Stop()
{
    if(thread.joinable())
    {
        {
            std::lock_guard<std::mutex> lock(mutex);
            stopping = true;
        }

        eventfd_write(wake_fd, 1);
        thread.join();
    }
}

void LightEngine::SetFrame(const Frame& frame)
{
    {
        std::lock_guard<std::mutex> lock(mutex);

        if(have_frame && frame == pending_frame)
        {
            return;
        }

        pending_frame = frame;
        have_frame    = true;
        frame_changed = true;
    }

    eventfd_write(wake_fd, 1);
}

void LightEngine::SetState(LinkState new_state)
{
    if(state_reported && new_state == state)
    {
        return;
    }

    state          = new_state;
    state_reported = true;

    if(on_state)
    {
        on_state(state, transport->ModelID(), transport->Location());
    }
}

/*---------------------------------------------------------*\
| Wait for a new frame, dongle input or a point in time     |
\*---------------------------------------------------------*/
void LightEngine::Sleep(clock::time_point until)
{
    const auto remaining = std::chrono::ceil<std::chrono::milliseconds>(until - clock::now()).count();

    pollfd fds[2] = { { wake_fd, POLLIN, 0 }, { transport->PollFd(), POLLIN, 0 } };

    if(poll(fds, 2, (int)std::clamp<long long>(remaining, 0, 60000)) > 0 && (fds[0].revents & POLLIN))
    {
        eventfd_t value;
        eventfd_read(wake_fd, &value);
    }
}

void LightEngine::SendQueries()
{
    transport->Send(BuildQuery(CMD_LINK));
    transport->Send(BuildQuery(CMD_MODEL));
}

void LightEngine::HandleInput()
{
    Packet packet;

    while(transport->Receive(packet))
    {
        if(packet[1] == CMD_LINK)
        {
            link_down     = (packet[REPLY_LINK] == 0);
            missed_checks = 0;
        }
        else if(packet[1] == CMD_MODEL)
        {
            missed_checks = 0;
        }
    }

    if(link_down)
    {
        transport->ForgetModel();
    }
}

/*---------------------------------------------------------*\
| Returns the earliest time the next frame may start        |
\*---------------------------------------------------------*/
LightEngine::clock::time_point LightEngine::SendFrame(const Frame& frame)
{
    const clock::time_point   start   = clock::now();
    const std::vector<Packet> packets = BuildFrame(reducer.Reduce(frame, MaxColorsForPackets(config.max_packets)));

    for(const Packet& packet : packets)
    {
        if(transport->Send(packet) != SendResult::Ok)
        {
            break;
        }
    }

    return(start + std::max<EngineConfig::us>(config.min_frame, config.per_packet * packets.size()));
}

/*---------------------------------------------------------*\
| Open the dongle if needed. Returns whether it is open.    |
\*---------------------------------------------------------*/
bool LightEngine::Connect()
{
    if(transport->IsOpen())
    {
        return(true);
    }

    link_down     = false;
    missed_checks = 0;

    switch(transport->Open())
    {
        case OpenResult::Ok:                return(true);
        case OpenResult::NotFound:          SetState(LinkState::NoDongle);      break;
        case OpenResult::PermissionDenied:  SetState(LinkState::NoPermission);  break;
        case OpenResult::Busy:              SetState(LinkState::DongleBusy);    break;
        case OpenResult::Failed:            SetState(LinkState::DongleError);   break;
    }

    return(false);
}

/*---------------------------------------------------------*\
| Not connected: look for the dongle, then ask who is there |
\*---------------------------------------------------------*/
void LightEngine::Search()
{
    if(clock::now() >= next_check)
    {
        next_check = clock::now() + config.retry;

        if(Connect())
        {
            SendQueries();
        }
    }

    Sleep(next_check);
    HandleInput();

    if(!transport->IsOpen())
    {
        return;
    }

    if(transport->ModelVerified())
    {
        missed_checks = 0;
        next_check    = clock::now() + config.link_check;
        SetState(LinkState::Connected);
    }
    else if(transport->ModelID() != 0)
    {
        SetState(LinkState::WrongModel);
    }
    else if(link_down || clock::now() >= next_check)
    {
        SetState(LinkState::WaitingForKeyboard);
    }
}

/*---------------------------------------------------------*\
| Connected: is the keyboard still there?                   |
\*---------------------------------------------------------*/
bool LightEngine::StillConnected()
{
    if(clock::now() >= next_check)
    {
        next_check = clock::now() + config.link_check;

        if(++missed_checks > MAX_MISSED_CHECKS)
        {
            transport->ForgetModel();
        }
        else
        {
            transport->Send(BuildQuery(CMD_LINK));
        }
    }

    HandleInput();

    if(transport->IsOpen() && transport->ModelVerified())
    {
        return(true);
    }

    next_check = clock::now() + config.retry;
    SetState(transport->IsOpen() ? LinkState::WaitingForKeyboard : LinkState::NoDongle);

    return(false);
}

void LightEngine::Run()
{
    clock::time_point next_frame{};         /* earliest start of the next frame       */
    clock::time_point last_frame{};
    clock::time_point last_change{};
    bool              connected = false;
    bool              resend    = true;     /* the keyboard does not have our frame   */
    unsigned int      confirms  = 0;        /* quick repeats left for this frame      */

    next_check = clock::now();

    while(true)
    {
        Frame frame;
        bool  have;
        bool  changed;

        {
            std::lock_guard<std::mutex> lock(mutex);

            if(stopping)
            {
                break;
            }

            frame   = pending_frame;
            have    = have_frame;
            changed = frame_changed;

            /*---------------------------------------------*\
            | A frame is only used up when it is sent below |
            \*---------------------------------------------*/
            if(connected && clock::now() >= next_frame)
            {
                frame_changed = false;
            }
        }

        if(!connected)
        {
            Search();
            connected = transport->IsOpen() && transport->ModelVerified();
            resend    = true;
            continue;
        }

        const clock::time_point now = clock::now();

        if(changed || resend)
        {
            last_change = now;
        }

        const clock::time_point repeat_at = last_frame + (confirms > 0 ? config.confirm : config.keepalive);
        const bool              idle      = (config.idle_timeout.count() > 0) && (now - last_change >= config.idle_timeout);

        if(have && now >= next_frame && (changed || resend || (!idle && now >= repeat_at)))
        {
            confirms   = (changed || resend) ? config.confirm_count : (confirms > 0 ? confirms - 1 : 0);
            next_frame = SendFrame(frame);
            last_frame = now;
            changed    = false;
            resend     = false;
        }

        connected = StillConnected();

        if(!connected)
        {
            continue;
        }

        clock::time_point wake_at = next_check;

        if(changed)
        {
            wake_at = std::min(wake_at, next_frame);
        }
        else if(have && !idle)
        {
            wake_at = std::min(wake_at, std::max(next_frame, last_frame + (confirms > 0 ? config.confirm : config.keepalive)));
        }

        Sleep(wake_at);
    }

    transport->Close();
}

}

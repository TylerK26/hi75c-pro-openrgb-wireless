/*---------------------------------------------------------*\
| Transport.cpp                                             |
|                                                           |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#include "Transport.h"

namespace hi75c
{

OpenResult Transport::Open()
{
    Close();

    return(RawOpen());
}

void Transport::Close()
{
    ForgetModel();
    RawClose();
}

void Transport::ForgetModel()
{
    model_verified = false;
    model_id       = 0;
}

SendResult Transport::Send(const Packet& packet)
{
    if(!IsAllowed(packet))
    {
        return(SendResult::Rejected);
    }

    if(packet[1] == CMD_LIVE_COLOR && !model_verified)
    {
        return(SendResult::Rejected);
    }

    if(!IsOpen())
    {
        return(SendResult::IoError);
    }

    if(!RawWrite(packet))
    {
        Close();
        return(SendResult::IoError);
    }

    return(SendResult::Ok);
}

bool Transport::Receive(Packet& packet)
{
    while(IsOpen())
    {
        switch(RawRead(packet))
        {
            case ReadResult::Report:
                if(packet[1] == CMD_MODEL)
                {
                    model_id       = packet[REPLY_MODEL];
                    model_verified = (model_id == MODEL_HI75C_PRO);
                }
                return(true);

            case ReadResult::Skipped:
                continue;

            case ReadResult::Empty:
                return(false);

            case ReadResult::IoError:
                Close();
                return(false);
        }
    }

    return(false);
}

}

/*---------------------------------------------------------*\
| Transport.h                                               |
|                                                           |
|   The only way to talk to the dongle. Send() is not       |
|   virtual: every backend goes through the same allowlist, |
|   and colors are refused until the keyboard behind the    |
|   dongle has identified itself as a Hi75C Pro.            |
|                                                           |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#pragma once

#include "Protocol.h"

#include <string>

namespace hi75c
{
    enum class OpenResult
    {
        Ok,
        NotFound,           /* no dongle plugged in                     */
        PermissionDenied,   /* udev rule missing                        */
        Busy,               /* another program of ours holds the dongle */
        Failed,
    };

    enum class SendResult
    {
        Ok,
        Rejected,           /* refused before reaching the hardware     */
        IoError,            /* the device is gone, it has been closed   */
    };

    class Transport
    {
    public:
        virtual ~Transport() {}

        OpenResult          Open();
        void                Close();

        virtual bool        IsOpen() const      = 0;
        virtual int         PollFd() const      = 0;    /* readable when input is pending */
        virtual std::string Location() const    = 0;

        SendResult          Send(const Packet& packet);

        /*-------------------------------------------------*\
        | Next pending vendor report, without blocking.     |
        | Key and mouse reports share the interface and are |
        | dropped here.                                     |
        \*-------------------------------------------------*/
        bool                Receive(Packet& packet);

        bool                ModelVerified() const   { return(model_verified); }
        uint8_t             ModelID() const         { return(model_id); }

        /* Require a new model reply before the next color */
        void                ForgetModel();

    protected:
        enum class ReadResult { Report, Skipped, Empty, IoError };

        virtual OpenResult  RawOpen()                       = 0;
        virtual void        RawClose()                      = 0;
        virtual bool        RawWrite(const Packet& packet)  = 0;
        virtual ReadResult  RawRead(Packet& packet)         = 0;

    private:
        bool                model_verified  = false;
        uint8_t             model_id        = 0;
    };
}

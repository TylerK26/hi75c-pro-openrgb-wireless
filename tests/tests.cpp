/*---------------------------------------------------------*\
| tests.cpp                                                 |
|                                                           |
|   Runs without hardware.                                  |
|                                                           |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#include "HidrawTransport.h"
#include "Layout.h"
#include "LightEngine.h"
#include "Palette.h"
#include "Protocol.h"

#include <atomic>
#include <cmath>
#include <cstdio>
#include <deque>
#include <map>
#include <mutex>
#include <set>
#include <sstream>

#include <sys/socket.h>
#include <unistd.h>

using namespace hi75c;
using namespace std::chrono_literals;

static int failures = 0;

#define CHECK(condition)                                                        \
    do                                                                          \
    {                                                                           \
        if(!(condition))                                                        \
        {                                                                       \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #condition);    \
            failures++;                                                         \
        }                                                                       \
    } while(0)

static Packet FromHex(const char* text)
{
    std::istringstream stream(text);
    Packet             packet{};
    unsigned int       byte;

    for(std::size_t i = 0; i < PACKET_LEN && (stream >> std::hex >> byte); i++)
    {
        packet[i] = (uint8_t)byte;
    }

    return(packet);
}

static Packet WithCommand(uint8_t command, std::size_t extra_index = 0, uint8_t extra = 0)
{
    Packet packet = BuildQuery(command);

    if(extra_index != 0)
    {
        packet[extra_index] = extra;
    }

    packet[PACKET_LEN - 1] = Checksum(packet);

    return(packet);
}

static Packet ModelReply(uint8_t model)
{
    return(WithCommand(CMD_MODEL, REPLY_MODEL, model));
}

/*---------------------------------------------------------*\
| Packet encoder                                            |
\*---------------------------------------------------------*/
static void TestVectors()
{
    CHECK(BuildQuery(CMD_MODEL)     == FromHex("13 05 01 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 19"));
    CHECK(BuildSolid({ 255, 0, 0 }) == FromHex("13 88 01 00 23 ff 00 00 00 00 00 00 00 00 00 00 00 00 00 be"));

    const std::vector<Packet> escape = BuildFrame({ { { 255, 0, 0 }, { 0 } } });

    CHECK(escape.size() == 1);
    CHECK(escape[0]     == FromHex("13 88 01 00 15 ff 00 00 01 00 00 00 00 00 00 00 00 00 00 b1"));

    const std::vector<Packet> split = BuildFrame({ { { 0, 0, 255 }, { 14, 9, 15, 21 } }, { { 255, 0, 0 }, { 0, 82, 77, 83, 89 } } });

    CHECK(split.size() == 2);
    CHECK(split[0]     == FromHex("13 88 02 00 1e 00 00 ff 04 0e 09 0f 15 ff 00 00 05 00 52 4f"));
    CHECK(split[1]     == FromHex("13 88 02 01 13 4d 53 59 00 00 00 00 00 00 00 00 00 00 00 aa"));

    const Packet captured = FromHex("13 88 02 00 1e 00 1c e7 06 2b 31 26 32 27 2d 00 9f ff 01 6b");

    CHECK(Checksum(captured) == 0x6b);
}

/*---------------------------------------------------------*\
| Safety: what may reach the hardware                       |
\*---------------------------------------------------------*/
static void TestAllowlist()
{
    int sockets[2];

    CHECK(socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK, 0, sockets) == 0);

    HidrawTransport transport(sockets[0]);
    uint8_t         buffer[64];
    Packet          received;

    auto nothing_written = [&]() { return(recv(sockets[1], buffer, sizeof(buffer), 0) < 0); };

    /* Pretend the right keyboard answered, so only the allowlist is left to refuse */
    const Packet good_model = ModelReply(MODEL_HI75C_PRO);

    CHECK(write(sockets[1], good_model.data(), good_model.size()) == (ssize_t)PACKET_LEN);
    CHECK(transport.Receive(received) && transport.ModelVerified());

    for(int command = 0; command < 256; command++)
    {
        const bool       allowed = (command == 0x88 || command == 0x05 || command == 0x07);
        const SendResult result  = transport.Send(WithCommand((uint8_t)command));

        CHECK(result == (allowed ? SendResult::Ok : SendResult::Rejected));
        CHECK(nothing_written() == !allowed);
    }

    /* Queries with data, a wrong report ID and a wrong checksum */
    CHECK(transport.Send(WithCommand(CMD_MODEL, 5, 1)) == SendResult::Rejected);
    CHECK(transport.Send(WithCommand(CMD_LINK, 18, 1)) == SendResult::Rejected);

    Packet wrong_id = BuildSolid({});
    wrong_id[0]     = 0x06;
    wrong_id[19]    = Checksum(wrong_id);
    CHECK(transport.Send(wrong_id) == SendResult::Rejected);

    Packet wrong_sum = BuildSolid({});
    wrong_sum[19]++;
    CHECK(transport.Send(wrong_sum) == SendResult::Rejected);
    CHECK(nothing_written());

    /* Another keyboard on the same dongle ID gets no colors */
    const Packet other_model = ModelReply(0xC3);

    CHECK(write(sockets[1], other_model.data(), other_model.size()) == (ssize_t)PACKET_LEN);
    CHECK(transport.Receive(received) && !transport.ModelVerified());
    CHECK(transport.Send(BuildSolid({ 1, 2, 3 })) == SendResult::Rejected);
    CHECK(nothing_written());
    CHECK(transport.Send(BuildQuery(CMD_MODEL)) == SendResult::Ok);

    /* Key reports are skipped, and a closed device is noticed */
    const uint8_t key_report[21] = { 0x04, 1 };

    CHECK(write(sockets[1], key_report, sizeof(key_report)) == (ssize_t)sizeof(key_report));
    CHECK(!transport.Receive(received) && transport.IsOpen());

    close(sockets[1]);
    CHECK(!transport.Receive(received) && !transport.IsOpen());

    /* No model reply, no colors */
    CHECK(socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK, 0, sockets) == 0);
    HidrawTransport fresh(sockets[0]);
    CHECK(fresh.Send(BuildSolid({ 1, 2, 3 })) == SendResult::Rejected);
    CHECK(recv(sockets[1], buffer, sizeof(buffer), 0) < 0);
    close(sockets[1]);
}

static void TestDescriptor()
{
    /* First collections of interface 1, as reported by the dongle */
    const std::vector<uint8_t> vendor = { 0x06, 0x02, 0xff, 0x09, 0x02, 0xa1, 0x01, 0x85, 0x13, 0x75, 0x08, 0x95, 0x13,
                                          0x09, 0x02, 0x81, 0x00, 0x09, 0x02, 0x91, 0x00, 0xc0 };
    const std::vector<uint8_t> keyboard = { 0x05, 0x01, 0x09, 0x06, 0xa1, 0x01, 0x05, 0x07, 0x75, 0x08, 0x95, 0x05, 0x81, 0x00, 0xc0 };

    CHECK(HasVendorChannel(vendor));
    CHECK(!HasVendorChannel(keyboard));
    CHECK(!HasVendorChannel({}));
    CHECK(!HasVendorChannel({ 0x06, 0x02 }));
}

/*---------------------------------------------------------*\
| Layout                                                    |
\*---------------------------------------------------------*/
static void TestLayout()
{
    const std::set<int> unused = { 6, 23, 29, 41, 47, 71, 75, 76, 84 };
    std::set<int>       indices;
    std::set<std::string> names;

    for(const Key& key : KEYS)
    {
        CHECK(key.index < 90);
        CHECK(key.column < MATRIX_WIDTH);
        CHECK(unused.count(key.index) == 0);
        indices.insert(key.index);
        names.insert(key.name);
    }

    CHECK(indices.size() == KEY_COUNT);
    CHECK(names.size()   == KEY_COUNT);
    CHECK(indices.size() + unused.size() == 90);

    std::set<unsigned int> placed;

    for(unsigned int led : BuildMatrixMap())
    {
        if(led != MATRIX_EMPTY)
        {
            placed.insert(led);
        }
    }

    CHECK(placed.size() == KEY_COUNT);

    /* Left to right within each row */
    for(unsigned int led = 1; led < KEY_COUNT; led++)
    {
        CHECK(KEYS[led].Row() > KEYS[led - 1].Row() || KEYS[led].column > KEYS[led - 1].column);
    }
}

/*---------------------------------------------------------*\
| Color reduction                                           |
\*---------------------------------------------------------*/
static std::map<uint8_t, Color> KeyColors(const std::vector<ColorGroup>& groups)
{
    std::map<uint8_t, Color> colors;

    for(const ColorGroup& group : groups)
    {
        for(uint8_t key : group.keys)
        {
            CHECK(colors.count(key) == 0);
            colors[key] = group.color;
        }
    }

    return(colors);
}

static Frame Gradient(int offset)
{
    Frame frame;

    for(unsigned int led = 0; led < KEY_COUNT; led++)
    {
        frame[led] = { (uint8_t)(led * 3), (uint8_t)(255 - led * 3), (uint8_t)(offset + led) };
    }

    return(frame);
}

static Frame MovingScene(int time)
{
    Frame frame;

    auto wave = [](double phase) { return((uint8_t)std::lround(127 + 120 * std::sin(phase))); };

    for(unsigned int led = 0; led < KEY_COUNT; led++)
    {
        const double x = KEYS[led].column / 16.0;
        const double y = KEYS[led].Row() / 6.0;

        frame[led] = { wave(3 * x + time * 0.02), wave(4 * y + 2 * x - time * 0.015), wave(5 * x * y + time * 0.01) };
    }

    return(frame);
}

static void TestPalette()
{
    CHECK(MaxColorsForPackets(10) == 14);
    CHECK(MaxColorsForPackets(1)  == 1);

    PaletteReducer reducer;
    Frame          frame{};

    /* One color, and 14 colors, stay exact */
    CHECK(reducer.Reduce(frame, 14).size() == 1);
    CHECK(BuildFrame(reducer.Reduce(frame, 14)).size() == 7);

    for(unsigned int led = 0; led < KEY_COUNT; led++)
    {
        frame[led] = { (uint8_t)(led % 14), 7, 9 };
    }

    std::map<uint8_t, Color> exact = KeyColors(reducer.Reduce(frame, 14));

    CHECK(exact.size() == KEY_COUNT);

    for(unsigned int led = 0; led < KEY_COUNT; led++)
    {
        CHECK(exact[KEYS[led].index] == frame[led]);
    }

    /* 81 colors: every key listed once, within the packet budget, and close */
    for(int offset = 0; offset < 100; offset++)
    {
        const Frame                   gradient = Gradient(offset);
        const std::vector<ColorGroup> groups   = reducer.Reduce(gradient, 14);
        std::map<uint8_t, Color>      colors   = KeyColors(groups);

        CHECK(groups.size() <= 14);
        CHECK(BuildFrame(groups).size() <= 10);
        CHECK(colors.size() == KEY_COUNT);

        for(unsigned int led = 0; led < KEY_COUNT; led++)
        {
            CHECK(std::abs(colors[KEYS[led].index].r - gradient[led].r) < 40);
            CHECK(std::abs(colors[KEYS[led].index].g - gradient[led].g) < 40);
        }
    }

    /*-----------------------------------------------------*\
    | In a slowly moving picture keys must not hop between  |
    | palette entries. Clustering every frame from scratch  |
    | gives about 37 visible jumps per frame here.          |
    \*-----------------------------------------------------*/
    PaletteReducer           moving;
    std::map<uint8_t, Color> before;
    int                      jumps = 0;

    for(int time = 0; time < 150; time++)
    {
        std::map<uint8_t, Color> after = KeyColors(moving.Reduce(MovingScene(time), 14));

        for(const auto& key : before)
        {
            const Color a = key.second;
            const Color b = after[key.first];

            jumps += (std::abs(a.r - b.r) + std::abs(a.g - b.g) + std::abs(a.b - b.b) > 20);
        }

        before = after;
    }

    CHECK(jumps / 149.0 < 6);
}

/*---------------------------------------------------------*\
| Sender thread, against a simulated dongle                 |
\*---------------------------------------------------------*/
struct FakeKeyboard
{
    typedef std::chrono::steady_clock clock;

    std::mutex                     mutex;
    bool                           plugged    = true;
    bool                           awake      = true;
    uint8_t                        model      = MODEL_HI75C_PRO;
    std::map<uint8_t, Color>       lit;             /* what the keys show              */
    std::vector<uint8_t>           stream;
    std::vector<clock::time_point> frames;          /* completed frames                */
    unsigned int                   colors_while_unknown = 0;
    bool                           answered   = false;

    template<typename F> auto With(F function)
    {
        std::lock_guard<std::mutex> lock(mutex);
        return(function(*this));
    }
};

class FakeTransport : public Transport
{
public:
    explicit FakeTransport(FakeKeyboard& keyboard) : keyboard(keyboard) {}

    bool        IsOpen() const override   { return(open); }
    int         PollFd() const override   { return(-1); }
    std::string Location() const override { return("fake"); }

protected:
    OpenResult RawOpen() override
    {
        std::lock_guard<std::mutex> lock(keyboard.mutex);
        open = keyboard.plugged;
        replies.clear();
        return(open ? OpenResult::Ok : OpenResult::NotFound);
    }

    void RawClose() override
    {
        open = false;
    }

    bool RawWrite(const Packet& packet) override
    {
        std::lock_guard<std::mutex> lock(keyboard.mutex);

        if(!keyboard.plugged)
        {
            return(false);
        }

        if(packet[1] == CMD_LINK)
        {
            replies.push_back(WithCommand(CMD_LINK, REPLY_LINK, keyboard.awake ? 1 : 0));
        }
        else if(packet[1] == CMD_MODEL && keyboard.awake)
        {
            replies.push_back(ModelReply(keyboard.model));
            keyboard.answered = true;
        }
        else if(packet[1] == CMD_LIVE_COLOR)
        {
            if(!keyboard.answered || keyboard.model != MODEL_HI75C_PRO)
            {
                keyboard.colors_while_unknown++;
            }

            if(packet[3] == 0)
            {
                keyboard.stream.clear();
            }

            keyboard.stream.insert(keyboard.stream.end(), packet.begin() + 5, packet.begin() + 5 + (packet[4] & 0x0F));

            if(packet[3] + 1 == packet[2] && keyboard.awake)
            {
                keyboard.lit.clear();

                for(std::size_t pos = 0; pos + 4 <= keyboard.stream.size();)
                {
                    const Color color = { keyboard.stream[pos], keyboard.stream[pos + 1], keyboard.stream[pos + 2] };
                    const int   count = keyboard.stream[pos + 3];

                    pos += 4;

                    for(int key = 0; key < count && pos < keyboard.stream.size(); key++)
                    {
                        keyboard.lit[keyboard.stream[pos++]] = color;
                    }
                }

                keyboard.frames.push_back(FakeKeyboard::clock::now());
            }
        }

        return(true);
    }

    ReadResult RawRead(Packet& packet) override
    {
        std::lock_guard<std::mutex> lock(keyboard.mutex);

        if(!keyboard.plugged)
        {
            return(ReadResult::IoError);
        }

        if(replies.empty())
        {
            return(ReadResult::Empty);
        }

        packet = replies.front();
        replies.pop_front();
        return(ReadResult::Report);
    }

private:
    FakeKeyboard&      keyboard;
    std::deque<Packet> replies;
    bool               open = false;
};

static EngineConfig FastConfig()
{
    EngineConfig config;

    config.min_frame  = 10ms;
    config.per_packet = 1ms;
    config.keepalive  = 60ms;
    config.confirm    = 15ms;
    config.link_check = 40ms;
    config.retry      = 20ms;

    return(config);
}

static Frame Uniform(Color color)
{
    Frame frame;
    frame.fill(color);
    return(frame);
}

template<typename F> static bool Eventually(F condition)
{
    for(int attempt = 0; attempt < 400; attempt++)
    {
        if(condition())
        {
            return(true);
        }

        std::this_thread::sleep_for(5ms);
    }

    return(false);
}

static void TestEngine()
{
    FakeKeyboard           keyboard;
    std::atomic<LinkState> state{ LinkState::NoDongle };

    LightEngine engine(std::make_unique<FakeTransport>(keyboard), FastConfig(),
        [&state](LinkState new_state, uint8_t, const std::string&) { state = new_state; });

    auto shows  = [&keyboard](Color color) { return(keyboard.With([color](FakeKeyboard& k) { return(k.lit.size() == KEY_COUNT && k.lit[0] == color && k.lit[89] == color); })); };
    auto frames = [&keyboard]() { return(keyboard.With([](FakeKeyboard& k) { return(k.frames.size()); })); };

    engine.Start();

    /* Nothing is sent until someone asks for a color */
    CHECK(Eventually([&]() { return(state == LinkState::Connected); }));
    std::this_thread::sleep_for(100ms);
    CHECK(frames() == 0);

    engine.SetFrame(Uniform({ 1, 2, 3 }));
    CHECK(Eventually([&]() { return(shows({ 1, 2, 3 })); }));

    /* A new frame is repeated quickly in case the radio lost it */
    CHECK(Eventually([&]() { return(frames() >= 3); }));
    const auto quick = keyboard.With([](FakeKeyboard& k) { return(k.frames[2] - k.frames[0]); });
    CHECK(quick < 55ms);

    /* A static frame is repeated at the keepalive rate */
    const std::size_t before = frames();
    std::this_thread::sleep_for(330ms);
    const std::size_t repeats = frames() - before;
    CHECK(repeats >= 3 && repeats <= 6);

    /* Flooding never blocks, is paced, and ends on the newest frame */
    const std::size_t flood_start = frames();
    const auto        flood_time  = std::chrono::steady_clock::now();

    for(int i = 0; i < 2000; i++)
    {
        engine.SetFrame(Uniform({ (uint8_t)i, (uint8_t)(i >> 8), 0 }));
        std::this_thread::sleep_for(50us);
    }

    engine.SetFrame(Uniform({ 9, 9, 9 }));
    CHECK(Eventually([&]() { return(shows({ 9, 9, 9 })); }));

    const double elapsed_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - flood_time).count();
    CHECK(frames() - flood_start <= elapsed_ms / 10.0 + 2);

    /* Sleep: stop sending. Wake: the frame set meanwhile comes back by itself */
    keyboard.With([](FakeKeyboard& k) { k.awake = false; k.lit.clear(); return(0); });
    CHECK(Eventually([&]() { return(state == LinkState::WaitingForKeyboard); }));
    engine.SetFrame(Uniform({ 4, 5, 6 }));
    keyboard.With([](FakeKeyboard& k) { k.awake = true; return(0); });
    CHECK(Eventually([&]() { return(shows({ 4, 5, 6 })); }));

    /* Unplug and replug */
    keyboard.With([](FakeKeyboard& k) { k.plugged = false; k.lit.clear(); k.answered = false; return(0); });
    CHECK(Eventually([&]() { return(state == LinkState::NoDongle); }));
    keyboard.With([](FakeKeyboard& k) { k.plugged = true; return(0); });
    CHECK(Eventually([&]() { return(shows({ 4, 5, 6 })); }));
    CHECK(state == LinkState::Connected);

    /* Replug with some other keyboard */
    keyboard.With([](FakeKeyboard& k) { k.plugged = false; return(0); });
    CHECK(Eventually([&]() { return(state == LinkState::NoDongle); }));
    const std::size_t other_start = frames();
    keyboard.With([](FakeKeyboard& k) { k.plugged = true; k.model = 0xC3; return(0); });
    CHECK(Eventually([&]() { return(state == LinkState::WrongModel); }));
    engine.SetFrame(Uniform({ 7, 7, 7 }));
    std::this_thread::sleep_for(100ms);
    CHECK(frames() == other_start);

    engine.Stop();
    CHECK(keyboard.With([](FakeKeyboard& k) { return(k.colors_while_unknown); }) == 0);
}

static void TestIdleTimeout()
{
    FakeKeyboard keyboard;
    EngineConfig config = FastConfig();

    config.idle_timeout = 150ms;

    LightEngine engine(std::make_unique<FakeTransport>(keyboard), config, nullptr);
    auto        frames = [&keyboard]() { return(keyboard.With([](FakeKeyboard& k) { return(k.frames.size()); })); };

    engine.Start();
    engine.SetFrame(Uniform({ 1, 1, 1 }));
    CHECK(Eventually([&]() { return(frames() > 0); }));
    std::this_thread::sleep_for(300ms);

    const std::size_t idle = frames();
    std::this_thread::sleep_for(200ms);
    CHECK(frames() == idle);

    engine.SetFrame(Uniform({ 2, 2, 2 }));
    CHECK(Eventually([&]() { return(frames() > idle); }));
}

int main()
{
    TestVectors();
    TestAllowlist();
    TestDescriptor();
    TestLayout();
    TestPalette();
    TestEngine();
    TestIdleTimeout();

    std::printf(failures == 0 ? "all tests passed\n" : "%d checks failed\n", failures);

    return(failures == 0 ? 0 : 1);
}

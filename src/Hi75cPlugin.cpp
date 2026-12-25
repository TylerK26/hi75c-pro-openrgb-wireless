/*---------------------------------------------------------*\
| Hi75cPlugin.cpp                                           |
|                                                           |
|   Registers the keyboard as a virtual controller through  |
|   the plugin API, without linking to OpenRGB internals.   |
|                                                           |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#include "Hi75cPlugin.h"

#include "HidrawTransport.h"

#include <QVBoxLayout>

#include <algorithm>
#include <chrono>
#include <thread>

using namespace hi75c;

static const char* const DEVICE_NAME  = "LEOBOG Hi75C Pro (2.4G)";
static const char* const SETTINGS_KEY = "Hi75CProDongle";

enum
{
    MODE_DIRECT = 0,
    MODE_OFF    = 1,
};

/* Levels of OpenRGB's LogManager */
#define PLUGIN_LOG_WARN(...)    api->LogEntry(__FILE__, __LINE__, 2, "[Hi75C Pro 2.4G] " __VA_ARGS__)
#define PLUGIN_LOG_INFO(...)    api->LogEntry(__FILE__, __LINE__, 3, "[Hi75C Pro 2.4G] " __VA_ARGS__)

Hi75cPlugin::~Hi75cPlugin()
{
}

OpenRGBPluginInfo Hi75cPlugin::GetPluginInfo()
{
    OpenRGBPluginInfo info;

    info.Name            = "LEOBOG Hi75C Pro (2.4 GHz)";
    info.Description     = "Per-key RGB for the LEOBOG Hi75C Pro through its 2.4 GHz dongle (3554:FA09).";
    info.Version         = "1.0.0";
    info.Location        = OPENRGB_PLUGIN_LOCATION_INFORMATION;
    info.Label           = "Hi75C Pro 2.4G";
    info.ProtocolVersion = OPENRGB_PLUGIN_API_VERSION;

    return(info);
}

unsigned int Hi75cPlugin::GetPluginAPIVersion()
{
    return(OPENRGB_PLUGIN_API_VERSION);
}

QWidget* Hi75cPlugin::GetWidget()
{
    return(widget);
}

QMenu* Hi75cPlugin::GetTrayMenu()
{
    return(nullptr);
}

/*---------------------------------------------------------*\
| Optional overrides in OpenRGB.json                        |
\*---------------------------------------------------------*/
EngineConfig Hi75cPlugin::ReadConfig()
{
    EngineConfig         config;
    const nlohmann::json settings = api->GetSettings(SETTINGS_KEY);

    auto number = [&settings](const char* name, long long fallback, long long low, long long high)
    {
        if(settings.is_object() && settings.contains(name) && settings[name].is_number_integer())
        {
            return(std::clamp(settings[name].get<long long>(), low, high));
        }

        return(fallback);
    };

    config.max_packets  = (unsigned int)number("max_packets", config.max_packets, 7, 29);
    config.min_frame    = std::chrono::milliseconds(number("min_frame_ms", 40, 20, 1000));
    config.keepalive    = std::chrono::milliseconds(number("keepalive_ms", 750, 100, 10000));
    config.idle_timeout = std::chrono::seconds(number("idle_timeout_s", 0, 0, 86400));

    return(config);
}

void Hi75cPlugin::Load(OpenRGBPluginAPIInterface* plugin_api)
{
    api    = plugin_api;
    widget = new QWidget();
    status = new QLabel(widget);
    status->setWordWrap(true);
    status->setTextInteractionFlags(Qt::TextSelectableByMouse);

    QVBoxLayout* layout = new QVBoxLayout(widget);
    layout->addWidget(status);
    layout->addStretch();

    /*-----------------------------------------------------*\
    | The state callback runs on the sender thread. It only |
    | posts to the UI thread: registering a controller from |
    | here would block on the UI thread, which may itself   |
    | be waiting for the sender thread in Unload().         |
    \*-----------------------------------------------------*/
    engine = std::make_unique<LightEngine>(std::make_unique<HidrawTransport>(), ReadConfig(),
        [this](LinkState state, uint8_t model_id, const std::string& location)
        {
            const QString path = QString::fromStdString(location);

            QMetaObject::invokeMethod(this, [this, state, model_id, path]() { StateChanged(state, model_id, path); }, Qt::QueuedConnection);
        });

    engine->Start();
}

void Hi75cPlugin::StateChanged(LinkState state, unsigned int model_id, const QString& location)
{
    /* Posted before Unload() ran */
    if(!engine)
    {
        return;
    }

    PLUGIN_LOG_INFO("%s (model 0x%02X, %s)", LinkStateText(state), model_id, location.toStdString().c_str());

    if(state == LinkState::Connected && controller == nullptr)
    {
        RegisterController(location.toStdString());
    }

    QString text = QString("<b>LEOBOG Hi75C Pro over 2.4 GHz</b><br>Status: %1").arg(LinkStateText(state));

    const nlohmann::json server = api->GetSettings("Server");

    if(!server.is_object() || !server.contains("all_controllers") || server["all_controllers"] != true)
    {
        text += "<br><br>SDK clients such as ambient lighting cannot see this keyboard yet. "
                "Turn on <i>Serve All Controllers</i> in the server settings and restart OpenRGB.";

        PLUGIN_LOG_WARN("Server setting \"Serve All Controllers\" is off, SDK clients will not see this keyboard");
    }

    status->setText(text);
}

RGBController_Setup Hi75cPlugin::BuildSetup(const std::string& location)
{
    RGBController_Setup setup{};

    setup.name        = DEVICE_NAME;
    setup.vendor      = "LEOBOG";
    setup.description = "LEOBOG Hi75C Pro through its 2.4 GHz dongle";
    setup.location    = "HID: " + location;
    setup.type        = DEVICE_TYPE_KEYBOARD;
    setup.active_mode = MODE_DIRECT;

    mode direct;
    direct.name       = "Direct";
    direct.value      = MODE_DIRECT;
    direct.flags      = MODE_FLAG_HAS_PER_LED_COLOR;
    direct.color_mode = MODE_COLORS_PER_LED;
    setup.modes.push_back(direct);

    mode off;
    off.name          = "Off";
    off.value         = MODE_OFF;
    off.color_mode    = MODE_COLORS_NONE;
    setup.modes.push_back(off);

    for(const Key& key : KEYS)
    {
        led new_led;
        new_led.name  = key.name;
        new_led.value = key.index;
        setup.leds.push_back(new_led);
    }

    std::vector<unsigned int> map = BuildMatrixMap();

    zone keyboard;
    keyboard.name       = "Keyboard";
    keyboard.type       = ZONE_TYPE_MATRIX;
    keyboard.leds_count = KEY_COUNT;
    keyboard.leds_min   = KEY_COUNT;
    keyboard.leds_max   = KEY_COUNT;
    keyboard.matrix_map.Set(MATRIX_HEIGHT, MATRIX_WIDTH, map.data());
    setup.zones.push_back(keyboard);

    return(setup);
}

/*---------------------------------------------------------*\
| Once registered, the controller stays for as long as the  |
| plugin is loaded, so that SDK clients keep working when   |
| the keyboard sleeps or the dongle is replugged.           |
\*---------------------------------------------------------*/
void Hi75cPlugin::RegisterController(const std::string& location)
{
    RGBController_Setup setup = BuildSetup(location);

    setup.object_ptr       = this;
    setup.DeviceUpdateLEDs = &Hi75cPlugin::UpdateCallback;
    setup.DeviceUpdateMode = &Hi75cPlugin::UpdateCallback;

    registered_location = location;
    controller          = api->CreateVirtualRGBController(&setup);

    if(controller != nullptr)
    {
        api->RegisterVirtualRGBController(controller);
    }
}

void Hi75cPlugin::UpdateCallback(void* object)
{
    Hi75cPlugin* plugin = static_cast<Hi75cPlugin*>(object);

    plugin->active_callbacks++;
    plugin->PushColors();
    plugin->active_callbacks--;
}

void Hi75cPlugin::PushColors()
{
    Frame frame{};

    if(controller->GetActiveMode() == MODE_DIRECT)
    {
        for(unsigned int led = 0; led < KEY_COUNT; led++)
        {
            const RGBColor color = controller->GetColor(led);

            frame[led] = { (uint8_t)RGBGetRValue(color), (uint8_t)RGBGetGValue(color), (uint8_t)RGBGetBValue(color) };
        }
    }

    engine->SetFrame(frame);
}

void Hi75cPlugin::Unload()
{
    if(controller != nullptr)
    {
        api->UnregisterVirtualRGBController(controller);

        /*-------------------------------------------------*\
        | The controller is not deleted: OpenRGB's device   |
        | page still points to it, and deleting it crashes  |
        | OpenRGB on exit (found by openrgb-rk-r87pro). Its |
        | update thread therefore lives on, so take away    |
        | the pointers into this library and let a running  |
        | callback finish before the library is unloaded.   |
        \*-------------------------------------------------*/
        RGBController_Setup detached = BuildSetup(registered_location);
        api->UpdateVirtualRGBController(controller, &detached);

        do
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        while(active_callbacks > 0);

        controller = nullptr;
    }

    engine.reset();

    /* The widget belongs to OpenRGB */
    widget = nullptr;
    status = nullptr;
}

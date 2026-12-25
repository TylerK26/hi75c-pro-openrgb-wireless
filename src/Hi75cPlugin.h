/*---------------------------------------------------------*\
| Hi75cPlugin.h                                             |
|                                                           |
|   OpenRGB plugin for the LEOBOG Hi75C Pro over 2.4 GHz.   |
|   Plugin structure based on openrgb-rk-r87pro by          |
|   myxk1792 (GPL-2.0-or-later).                            |
|                                                           |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#pragma once

#include "OpenRGBPluginInterface.h"

#include "LightEngine.h"

#include <QLabel>
#include <QObject>
#include <QString>
#include <QWidget>

#include <atomic>
#include <memory>

class Hi75cPlugin : public QObject, public OpenRGBPluginInterface
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID OpenRGBPluginInterface_IID FILE "metadata.json")
    Q_INTERFACES(OpenRGBPluginInterface)

public:
    ~Hi75cPlugin() override;

    OpenRGBPluginInfo   GetPluginInfo() override;
    unsigned int        GetPluginAPIVersion() override;

    void                Load(OpenRGBPluginAPIInterface* plugin_api) override;
    QWidget*            GetWidget() override;
    QMenu*              GetTrayMenu() override;
    void                Unload() override;

    void                OnProfileAboutToLoad() override {}
    void                OnProfileLoad(nlohmann::json) override {}
    nlohmann::json      OnProfileSave() override { return(nullptr); }
    unsigned char*      OnSDKCommand(unsigned int, unsigned char*, unsigned int*) override { return(nullptr); }
    void                ProfileManagerUpdated(unsigned int) override {}
    void                ResourceManagerUpdated(unsigned int) override {}
    void                SettingsManagerUpdated(unsigned int) override {}

private:
    /*-----------------------------------------------------*\
    | Called by OpenRGB's per-device thread                 |
    \*-----------------------------------------------------*/
    static void         UpdateCallback(void* object);
    void                PushColors();

    /* UI thread */
    void                StateChanged(hi75c::LinkState state, unsigned int model_id, const QString& location);
    void                RegisterController(const std::string& location);
    RGBController_Setup BuildSetup(const std::string& location);
    hi75c::EngineConfig ReadConfig();

    OpenRGBPluginAPIInterface*           api        = nullptr;
    RGBControllerInterface*              controller = nullptr;
    std::unique_ptr<hi75c::LightEngine>  engine;
    std::atomic<int>                     active_callbacks{ 0 };
    std::string                          registered_location;
    QWidget*                             widget     = nullptr;
    QLabel*                              status     = nullptr;
};

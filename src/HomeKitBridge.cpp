#ifndef SMARTHOMEBRIDGE_DEVICESONLY

#include "HomeKitBridge.h"
#include "SmartHomeBridgeModule.h"
#include "NetworkModule.h"
#include "Switch/KnxChannelSwitch.h"
#include "Switch/HomeKitSwitch.h"
#include "Dimmer/KnxChannelDimmer.h"
#include "Dimmer/HomeKitDimmer.h"
#include "RGB/KnxChannelRGB.h"
#include "RGB/HomeKitRGB.h"
#include "Jalousie/KnxChannelJalousie.h"
#include "Jalousie/HomeKitJalousie.h"
#include "Rolladen/KnxChannelRolladen.h"
#include "Rolladen/HomeKitRolladen.h"
#include "Thermostat/KnxChannelThermostat.h"
#include "Thermostat/HomeKitThermostat.h"
#include "Display/KnxChannelDisplay.h"
#include "Display/HomeKitDisplay.h"
#include "Alarm/KnxChannelAlarm.h"
#include "Alarm/HomeKitAlarm.h"
#include "Fan/KnxChannelFan.h"
#include "Fan/HomeKitFan.h"
#include "DoorWindow/KnxChannelDoorWindow.h"
#include "DoorWindow/HomeKitDoorWindow.h"
#include "Scene/KnxChannelScene.h"
#include "Scene/HomeKitScene.h"
#include "Lock/KnxChannelLock.h"
#include "Lock/HomeKitLock.h"
#include <esp_http_server.h>
#include "HomeKitSdk/HomeKitDiagnostics.h"

extern "C" httpd_handle_t* int_handle; // HAP httpd handle, hap_platform_httpd.c of the SDK

// Setup id of HomeSpan (only part of the setup hash / QR code payload)
#define HOMEKIT_SETUP_ID "HSPN"
// Size of the queue of changed characteristics waiting for the event notification (SDK default 8 is meant for
// single accessories). The messages are sent in batches by sdk/esp_hap_notifications.c, independent of this size.
// Maximum 255 (uint8_t).
#ifndef HOMEKIT_MAX_EVENT_NOTIFICATIONS
#define HOMEKIT_MAX_EVENT_NOTIFICATIONS 200
#endif

static volatile bool pairingModeTimedOut = false;

void HomeKitBridge::eventHandler(hap_event_t event, void* data)
{
    HomeKit::Diagnostics::onEvent(event, data);
    switch (event)
    {
        case HAP_EVENT_CTRL_PAIRED:
            logInfo("HomeKit", "Controller paired: %s", (const char*)data);
            break;
        case HAP_EVENT_CTRL_UNPAIRED:
            logInfo("HomeKit", "Controller unpaired: %s", (const char*)data);
            break;
        case HAP_EVENT_PAIRING_MODE_TIMED_OUT:
            // HomeSpan stays pairable without time limit
            pairingModeTimedOut = true;
            break;
        default:
            break;
    }
}

void HomeKitBridge::initialize(SmartHomeBridgeModule *bridge)
{
    _bridge = bridge;

    // before hap_init(): the SDK reads its keystore there
    HomeKit::Pairing::migrateFromHomeSpan();

    hap_set_debug_level(HAP_DEBUG_LEVEL_WARN);
    hap_cfg_t cfg;
    hap_get_config(&cfg);
    cfg.unique_param = UNIQUE_NONE; // keep the bridge name as it is
    cfg.max_event_notif_chars = HOMEKIT_MAX_EVENT_NOTIFICATIONS;
    hap_set_config(&cfg);

    // Ethernet and Wi-Fi are handled by the network module, the transport only selects the status flags of HAP
    if (hap_init(HAP_TRANSPORT_ETHERNET) != HAP_SUCCESS)
    {
        logError("HomeKit", "HAP init failed");
        return;
    }
    hap_register_event_handler(eventHandler);

    // Pairing code in the format XXX-XX-XXX
    char digits[9] = {};
    const char* code = (const char *)ParamBRI_PairingCode;
    uint8_t count = 0;
    for (uint8_t i = 0; i < BRI_PairingCodeLength && code[i] != 0 && count < 8; i++)
    {
        if (code[i] >= '0' && code[i] <= '9')
            digits[count++] = code[i];
    }
    if (count != 8)
        logError("HomeKit", "Invalid pairing code");
    char setupCode[11];
    snprintf(setupCode, sizeof(setupCode), "%.3s-%.2s-%.3s", digits, digits + 3, digits + 5);
    hap_set_setup_code(setupCode);
    hap_set_setup_id(HOMEKIT_SETUP_ID);

    // Bridge, AID 1
    new HomeKit::Accessory(1, bridge->getNameInUTF8(), HAP_CID_BRIDGE);
}

void HomeKitBridge::cancelClone()
{
    if (_cloneControllers != nullptr)
    {
        free(_cloneControllers);
        _cloneControllers = nullptr;
    }
    _cloneControllerCount = 0;
    _cloneAccessoryValid = false;
    memset(_cloneAccessoryData, 0, sizeof(_cloneAccessoryData));
}

bool HomeKitBridge::processCloneCommand(const std::string& cmd)
{
    using namespace HomeKit::Pairing;
    if (cmd.rfind("hka ", 0) == 0)
    {
        // accessory data, in parts (console lines are limited to 100 characters)
        if (_cloneAccessoryValid)
            cancelClone();
        std::string part = cmd.substr(4);
        size_t used = strlen(_cloneAccessoryData);
        if (used + part.length() > AccessoryDataLength)
        {
            logError("HomeKit", "Accessory data too long, start again with the first part");
            cancelClone();
            return true;
        }
        memcpy(_cloneAccessoryData + used, part.c_str(), part.length() + 1);
        used += part.length();
        if (used < AccessoryDataLength)
        {
            logInfo("HomeKit", "Accessory data: %d of %d characters", (int)used, (int)AccessoryDataLength);
            return true;
        }
        if (!decodeAccessory(_cloneAccessoryData, _cloneAccessory))
        {
            logError("HomeKit", "Invalid accessory data, start again with the first part");
            cancelClone();
            return true;
        }
        _cloneAccessoryValid = true;
        logInfo("HomeKit", "Accessory id: %.17s, now add the controllers with hkc and finish with 'hk save'", (const char*)_cloneAccessory.id);
        return true;
    }
    if (cmd.rfind("hkc ", 0) == 0)
    {
        if (!_cloneAccessoryValid)
        {
            logError("HomeKit", "Import the accessory data (hka) first");
            return true;
        }
        if (_cloneControllers == nullptr)
            _cloneControllers = (HomeSpanController*)HS_CALLOC(MaxControllers, sizeof(HomeSpanController));
        if (_cloneControllers == nullptr || _cloneControllerCount >= MaxControllers)
        {
            logError("HomeKit", "No more controllers possible");
            return true;
        }
        HomeSpanController& controller = _cloneControllers[_cloneControllerCount];
        if (!decodeController(cmd.substr(4).c_str(), controller) || !controller.allocated)
        {
            logError("HomeKit", "Invalid controller data");
            return true;
        }
        _cloneControllerCount++;
        logInfo("HomeKit", "Controller %d: %.36s", _cloneControllerCount, (const char*)controller.id);
        return true;
    }
    if (cmd == "hk save")
    {
        if (!_cloneAccessoryValid)
        {
            logError("HomeKit", "No cloned pairing data");
            return true;
        }
        if (saveClone(_cloneAccessory, _cloneControllers, _cloneControllerCount))
        {
            logInfo("HomeKit", "Cloned pairing data saved, restarting...");
            delay(500);
            ESP.restart();
        }
        logError("HomeKit", "Cloned pairing data could not be saved");
        cancelClone();
        return true;
    }
    if (cmd == "hk cancel")
    {
        cancelClone();
        logInfo("HomeKit", "Cloning cancelled");
        return true;
    }
    return false;
}

bool HomeKitBridge::processCommand(const std::string cmd, bool diagnoseKo)
{
    if (cmd == "hk")
    {
        showHelp();
        return true;
    }
    if (cmd == "hk info")
    {
        HomeKit::Pairing::printInfo();
        return true;
    }
    if (cmd == "hk export")
    {
        HomeKit::Pairing::printExport();
        return true;
    }
    if (cmd == "hk stats")
    {
        HomeKit::Diagnostics::printStats();
        return true;
    }
    if (cmd == "hk debug" || cmd == "hk debug on")
    {
        HomeKit::Diagnostics::setDebugLevel(HomeKit::Diagnostics::DebugLevel::On);
        logInfo("HomeKit", "Debug on: SDK messages and controller connects");
        return true;
    }
    if (cmd == "hk debug http")
    {
        HomeKit::Diagnostics::setDebugLevel(HomeKit::Diagnostics::DebugLevel::Http);
        logInfo("HomeKit", "Debug http: every HomeKit request and response (serial output)");
        return true;
    }
    if (cmd == "hk debug off")
    {
        HomeKit::Diagnostics::setDebugLevel(HomeKit::Diagnostics::DebugLevel::Off);
        logInfo("HomeKit", "Debug off");
        return true;
    }
    if (cmd == "hk unpair")
    {
        HomeKit::Pairing::unpairAll();
        return true;
    }
    if (cmd == "hk reset")
    {
        HomeKit::Pairing::resetPairings();
        return true;
    }
    return processCloneCommand(cmd);
}

void HomeKitBridge::showHelp()
{
    openbus.console.printHelpLine("hk info", "HomeKit device id and paired controllers");
    openbus.console.printHelpLine("hk stats", "HomeKit server statistics (connections, rejected requests, memory)");
    openbus.console.printHelpLine("hk debug [on|http|off]", "HomeKit debug output (http: every request, serial only)");
    openbus.console.printHelpLine("hk export", "Print the HomeKit pairing data for cloning");
    openbus.console.printHelpLine("hka <data>", "Clone: accessory data (two parts)");
    openbus.console.printHelpLine("hkc <data>", "Clone: controller data (once per controller)");
    openbus.console.printHelpLine("hk save", "Clone: save the pairing data and restart");
    openbus.console.printHelpLine("hk cancel", "Clone: discard the imported data");
    openbus.console.printHelpLine("hk unpair", "Delete all HomeKit pairings (device id stays)");
    openbus.console.printHelpLine("hk reset", "Delete HomeKit device id and pairings, restart");
}

SwitchBridge* HomeKitBridge::createSwitch(KnxChannelSwitch& channel,  uint8_t _channelIndex, uint8_t deviceType)
{
    int homekitAID = _channelIndex + 2; // Homekit bridge has AID1
    auto bridge = new HomeKitSwitch(homekitAID);
    channel.add(bridge);
    return bridge;
}

DimmerBridge* HomeKitBridge::createDimmer(KnxChannelDimmer& channel,  uint8_t _channelIndex, uint8_t deviceType)
{
    int homekitAID = _channelIndex + 2; // Homekit bridge has AID1
    auto bridge = new HomeKitDimmer(homekitAID);
    channel.add(bridge);
    return bridge;
}

RGBBridge* HomeKitBridge::createRGB(KnxChannelRGB& channel,  uint8_t _channelIndex, uint8_t deviceType)
{
    int homekitAID = _channelIndex + 2; // Homekit bridge has AID1
    auto bridge = new HomeKitRGB(homekitAID);
    channel.add(bridge);
    return bridge;
}

RolladenBridge* HomeKitBridge::createJalousien(KnxChannelJalousie& channel,  uint8_t _channelIndex, uint8_t deviceType)
{
    int homekitAID = _channelIndex + 2; // Homekit bridge has AID1
    auto bridge = new HomeKitJalousie(homekitAID);
    channel.add(bridge);
    return bridge;
}

RolladenBridge* HomeKitBridge::createRolladen(KnxChannelRolladen& channel,  uint8_t _channelIndex, uint8_t deviceType)
{
    int homekitAID = _channelIndex + 2; // Homekit bridge has AID1
    auto bridge = new HomeKitRolladen(homekitAID);
    channel.add(bridge);
    return bridge;
}

ThermostatBridge* HomeKitBridge::createThermostat(KnxChannelThermostat& channel,  uint8_t _channelIndex, uint8_t deviceType)
{
    int homekitAID = _channelIndex + 2; // Homekit bridge has AID1
    auto bridge = new HomeKitThermostat(homekitAID);
    channel.add(bridge);
    return bridge;
}

DeviceBridge* HomeKitBridge::createDisplay(KnxChannelDisplay& channel,  uint8_t _channelIndex, uint8_t deviceType)
{
    int homekitAID = _channelIndex + 2; // Homekit bridge has AID1
    auto bridge = new HomeKitDisplay(homekitAID);
    channel.add(bridge);
    return bridge;
}

AlarmBridge* HomeKitBridge::createSensor(KnxChannelAlarm& channel,  uint8_t _channelIndex, uint8_t deviceType)
{
    int homekitAID = _channelIndex + 2; // Homekit bridge has AID1
    auto bridge = new HomeKitAlarm(homekitAID);
    channel.add(bridge);
    return bridge;
}

FanBridge* HomeKitBridge::createFan(KnxChannelFan& channel,  uint8_t _channelIndex, uint8_t deviceType)
{
    int homekitAID = _channelIndex + 2; // Homekit bridge has AID1
    auto bridge = new HomeKitFan(homekitAID);
    channel.add(bridge);
    return bridge;
}

SceneBridge* HomeKitBridge::createScene(KnxChannelScene& channel,  uint8_t _channelIndex, uint8_t deviceType)
{
    int homekitAID = _channelIndex + 2; // Homekit bridge has AID1
    auto bridge = new HomeKitScene(homekitAID);
    channel.add(bridge);
    return bridge;
}

LockBridge* HomeKitBridge::createLock(KnxChannelLock& channel,  uint8_t _channelIndex, uint8_t deviceType)
{
    int homekitAID = _channelIndex + 2; // Homekit bridge has AID1
    auto bridge = new HomeKitLock(homekitAID);
    channel.add(bridge);
    return bridge;
}

DoorWindowBridge* HomeKitBridge::createDoorWindow(KnxChannelDoorWindow& channel,  uint8_t _channelIndex, uint8_t deviceType)
{
    int homekitAID = _channelIndex + 2; // Homekit bridge has AID1
    auto bridge = new HomeKitDoorWindow(homekitAID);
    channel.add(bridge);
    return bridge;
}

static void appendStackUsage(std::string& html, const char* prefix)
{
    uint32_t used, size;
    if (!HomeKit::Diagnostics::stackUsage(used, size))
        return;
    html += prefix;
    html += std::to_string(used);
    html += " von ";
    html += std::to_string(size);
}

void HomeKitBridge::registerWebPages()
{
#ifdef OPENBUS_WEBSERVER
    openbusNetwork.webserver.addMenuItem("Homekit", "/homekit", 50);
    openbusNetwork.webserver.addRoute(OpenBUS::Network::WEB_GET, "/homekit", [this](OpenBUS::Network::WebRequest&, OpenBUS::Network::WebResponse& res) {
        std::string html = "<div class='container'>";
        html += "<h1 style='margin-bottom:0.75em;'>Homekit</h1>";
        if (_started)
        {
            html += "<p style='margin-bottom:0.75em;'>Gekoppelte Controller: ";
            html += std::to_string(hap_get_paired_controller_count());
            appendStackUsage(html, "<br>Maximale Stack Verwendung: ");
            HomeKit::Diagnostics::appendHtml(html);
            html += "</p>";
            html += "<form method='post' action='/resetPairing' style='margin:0 0 0.75em 0;'>";
            html += "<input name='resetPairing' type='hidden' value='1'>";
            html += "<input type='submit' value='Alle Homekit Kopplungen L\xC3\xB6schen'>";
            html += "</form>";
            html += "<p class='meta'>Hinweis: Es werden nur Homekit-Kopplungen gelöschst. WLAN-Zugangsdaten bleiben erhalten.</p>";
        }
        html += "</div>";
        res.setLayout(true);
        res.setActiveMenu("/homekit");
        res.send(html.c_str());
    });
    openbusNetwork.webserver.addRoute(OpenBUS::Network::WEB_POST, "/resetPairing", [this](OpenBUS::Network::WebRequest&, OpenBUS::Network::WebResponse& res) {
        // The route exists before HomeKit runs
        if (_started)
            HomeKit::Pairing::unpairAll();
        res.setStatus(303);
        res.setHeader("Location", "/homekit");
        res.send("");
    });
#endif
}


void HomeKitBridge::initWebServer(WebServer &webServer)
{
    webServer.on("/resetPairing", HTTP_POST, [this]()
                 { this->serveResetPairingPage(); });
}

void HomeKitBridge::serveResetPairingPage()
{
    auto webServer = _bridge->getWebServer();

    String res = "<!DOCTYPE html><html lang=\"en\"><meta charset=\"UTF-8\"><meta http-equiv=\"refresh\" content=\"3;url=/\"><title>";
    res += "HomeKit Pairing Reset";
    res += "</title><body>";
    res += "<br>HomeKit Pairing reseted</br>";
    res += "</body>";
    webServer->send(200, "text/html;charset=UTF-8", res);
    // HomeSpan 'F': device id and pairings are deleted, restart (network credentials are kept)
    HomeKit::Pairing::resetPairings();
}

void HomeKitBridge::getInformation(std::string& result)
{
    result += "<h3>HomeKit Bridge</h3>";
    appendStackUsage(result, "\nMaximale Stack Verwendung: ");
    // HomeKit Factory Reset
    result += "<form method='post' action='/resetPairing'><input name='resetPairing' type='hidden' value='1'><input type='submit' value='Alle HomeKit Kopplungen Löschen'></form>";
    result += "<p class='meta'>Hinweis: Es werden nur Homekit-Kopplungen gelöschst. WLAN-Zugangsdaten bleiben erhalten.</p>";
}

const std::string HomeKitBridge::name()
{
    return "HomeKitBridge";
}

void HomeKitBridge::start(SmartHomeBridgeModule *bridge)
{
    BridgeBase::start(bridge);

    int ret = hap_start();
    if (ret != HAP_SUCCESS)
    {
        logError("HomeKit", "HAP start failed (%d)", ret);
        return;
    }
    _started = true;
    HomeKit::Pairing::updateConfigNumberOnDatabaseChange();
    HomeKit::Diagnostics::start(int_handle != nullptr ? *int_handle : nullptr);
    HomeKit::Pairing::printInfo();
}

void HomeKitBridge::loop()
{
    if (pairingModeTimedOut)
    {
        pairingModeTimedOut = false;
        if (hap_get_paired_controller_count() == 0)
            hap_pair_setup_re_enable();
    }
}

void HomeKitBridge::processInputKo(GroupObject &ko)
{
}


#endif

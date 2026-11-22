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

#ifndef HOMESPAN_STACK_SIZE
#define HOMESPAN_STACK_SIZE 8192
#endif

void HomeKitBridge::initialize(SmartHomeBridgeModule *bridge)
{
    _bridge = bridge;
    homeSpan.useEthernet();
    homeSpan.setSerialInputDisable(true);
    homeSpan.setPairingCode((const char *)ParamBRI_PairingCode);
    homeSpan.setPortNum(8080);
    homeSpan.begin(Category::Bridges, bridge->getNameInUTF8());
    new SpanAccessory();
    new Service::AccessoryInformation();
    new Characteristic::Identify();
}

bool HomeKitBridge::processCommand(const std::string cmd, bool diagnoseKo)
{
    if (cmd == "hk")
    {
        openbus.console.disableConsole(true);
        homeSpan.setSerialInputDisable(false);
        return true;
    }
    return false;
}

void HomeKitBridge::showHelp()
{
    openbus.console.printHelpLine("hk", "Switch to HomeKit console");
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
void HomeKitBridge::registerWebPages()
{
#ifdef OPENBUS_WEBSERVER
    openbusNetwork.webserver.addMenuItem("Homekit", "/homekit", 50);
    openbusNetwork.webserver.addRoute(OpenBUS::Network::WEB_GET, "/homekit", [this](OpenBUS::Network::WebRequest&, OpenBUS::Network::WebResponse& res) {
        std::string html = "<div class='container'>";
        html += "<h1 style='margin-bottom:0.75em;'>Homekit</h1>";
        auto handle = homeSpan.getAutoPollTask();
        if (handle != nullptr)
        {
            auto minFreeStack = uxTaskGetStackHighWaterMark(handle);
            if (minFreeStack != 0)
            {
                html += "<p style='margin-bottom:0.75em;'>Maximale Stack Verwendung: ";
                html += std::to_string(HOMESPAN_STACK_SIZE - minFreeStack);
                html += " von ";
                html += std::to_string(HOMESPAN_STACK_SIZE);
                html += "</p>";
                html += "<form method='post' action='/resetPairing' style='margin:0 0 0.75em 0;'>";
                html += "<input name='resetPairing' type='hidden' value='1'>";
                html += "<input type='submit' value='Alle Homekit Kopplungen L\xC3\xB6schen'>";
                html += "</form>";
                html += "<p class='meta'>Hinweis: Es werden nur Homekit-Kopplungen gelöschst. WLAN-Zugangsdaten bleiben erhalten.</p>";
            }
        }
        html += "</div>";
        res.setLayout(true);
        res.setActiveMenu("/homekit");
        res.send(html.c_str());
    });
    openbusNetwork.webserver.addRoute(OpenBUS::Network::WEB_POST, "/resetPairing", [this](OpenBUS::Network::WebRequest&, OpenBUS::Network::WebResponse& res) {
        // The route exists before HomeSpan runs
        if (homeSpan.getAutoPollTask() != nullptr)
            homeSpan.processSerialCommand("U");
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
    res + "HomeKit Pairing Reset";
    res += "</title><body>";
    res += "<br>HomeKit Pairing reseted</br>";
    res += "</body>";
    webServer->send(200, "text/html;charset=UTF-8", res);
    homeSpan.processSerialCommand("F");

}

void HomeKitBridge::getInformation(std::string& result)
{
    result += "<h3>HomeKit Bridge</h3>";
    auto handle = homeSpan.getAutoPollTask();
    if (handle != nullptr)
    {
        auto minFreeStack = uxTaskGetStackHighWaterMark(handle);
        if (minFreeStack != 0)
        {
            result += "\nMaximale Stack Verwendung: ";
            result += std::to_string(HOMESPAN_STACK_SIZE - minFreeStack);
            result += " von ";
            result += std::to_string(HOMESPAN_STACK_SIZE);
        }
    }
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
  

    homeSpan.autoPoll(HOMESPAN_STACK_SIZE);
}
void HomeKitBridge::loop()
{
}

void HomeKitBridge::processInputKo(GroupObject &ko)
{
}


#endif

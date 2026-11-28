#pragma once
#ifndef SMARTHOMEBRIDGE_DEVICESONLY

#include "HomeKitSdk/HomeKitSdk.h"
#include "HomeKitSdk/HomeKitPairing.h"
#include "SmartHomeBridgeModule.h"

class HomeKitBridge : public BridgeBase
{
    SmartHomeBridgeModule* _bridge;
    bool _started = false;
    // cloning (console commands hka / hkc / hk save)
    char _cloneAccessoryData[HomeKit::Pairing::AccessoryDataLength + 1] = {};
    bool _cloneAccessoryValid = false;
    HomeKit::Pairing::HomeSpanAccessory _cloneAccessory = {};
    HomeKit::Pairing::HomeSpanController* _cloneControllers = nullptr;
    uint8_t _cloneControllerCount = 0;

    void serveResetPairingPage();
    void cancelClone();
    bool processCloneCommand(const std::string& cmd);
    static void eventHandler(hap_event_t event, void* data);

public:
    virtual SwitchBridge* createSwitch(KnxChannelSwitch& channel, uint8_t _channelIndex /* this parameter is used in macros, do not rename */, uint8_t deviceType) override;
    virtual DimmerBridge* createDimmer(KnxChannelDimmer& channel, uint8_t _channelIndex /* this parameter is used in macros, do not rename */, uint8_t deviceType) override;
    virtual RGBBridge* createRGB(KnxChannelRGB& channel, uint8_t _channelIndex /* this parameter is used in macros, do not rename */, uint8_t deviceType) override;
    virtual RolladenBridge* createJalousien(KnxChannelJalousie& channel, uint8_t _channelIndex /* this parameter is used in macros, do not rename */, uint8_t deviceType) override;
    virtual RolladenBridge* createRolladen(KnxChannelRolladen& channel, uint8_t _channelIndex /* this parameter is used in macros, do not rename */, uint8_t deviceType) override;
    virtual ThermostatBridge* createThermostat(KnxChannelThermostat& channel, uint8_t _channelIndex /* this parameter is used in macros, do not rename */, uint8_t deviceType) override;
    virtual DeviceBridge*createDisplay(KnxChannelDisplay& channel, uint8_t _channelIndex /* this parameter is used in macros, do not rename */, uint8_t deviceType) override;
    virtual AlarmBridge* createSensor(KnxChannelAlarm& channel, uint8_t _channelIndex /* this parameter is used in macros, do not rename */, uint8_t deviceType) override;
    virtual FanBridge* createFan(KnxChannelFan& channel, uint8_t _channelIndex /* this parameter is used in macros, do not rename */, uint8_t deviceType) override;
    virtual DoorWindowBridge* createDoorWindow(KnxChannelDoorWindow& channel, uint8_t _channelIndex /* this parameter is used in macros, do not rename */, uint8_t deviceType) override;
    virtual SceneBridge* createScene(KnxChannelScene& channel, uint8_t _channelIndex /* this parameter is used in macros, do not rename */, uint8_t deviceType) override;
    virtual LockBridge* createLock(KnxChannelLock& channel, uint8_t _channelIndex /* this parameter is used in macros, do not rename */, uint8_t deviceType) override;

    virtual const std::string name() override;
    virtual void initialize(SmartHomeBridgeModule *bridge) override;
    virtual void initWebServer(WebServer& webServer) override;

    virtual void registerWebPages() override;
    virtual void start(SmartHomeBridgeModule *bridge) override;
    virtual void loop() override;
    virtual void processInputKo(GroupObject& ko) override;
    virtual bool processCommand(const std::string cmd, bool diagnoseKo) override;
    virtual void showHelp() override;
    virtual void getInformation(std::string& result) override;
};

#endif

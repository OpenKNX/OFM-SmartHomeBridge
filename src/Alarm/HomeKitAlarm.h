#pragma once
#if !defined(SMARTHOMEBRIDGE_DEVICESONLY) && !defined(OPENBUS_MATTER)

#include "../HomeKitSdk/HomeKitSdk.h"
#include "KnxChannelAlarm.h"

class HomeKitAlarm : public AlarmBridge
{
    int device;
    HomeKit::CharacteristicBase *currentValue = nullptr;
public:
    HomeKitAlarm(int device);
    virtual void setup(uint8_t _channelIndex) override;
    void createAccessory();

    boolean update();
    virtual void setDetected(bool value) override;
};

#endif
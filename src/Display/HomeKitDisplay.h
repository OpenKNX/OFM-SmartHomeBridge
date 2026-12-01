#pragma once
#if !defined(SMARTHOMEBRIDGE_DEVICESONLY) && !defined(OPENBUS_MATTER)

#include "../HomeKitSdk/HomeKitSdk.h"
#include "KnxChannelDisplay.h"

class HomeKitDisplay : public DeviceBridge
{
    int device;
    HomeKit::CharacteristicBase *currentValue = nullptr;
public:
    HomeKitDisplay(int device);
    virtual void setup(uint8_t _channelIndex) override;
    void createAccessory();

    boolean update();
    virtual void setValue(double value) override;
    virtual void setValue(const char* value) override;
};

#endif
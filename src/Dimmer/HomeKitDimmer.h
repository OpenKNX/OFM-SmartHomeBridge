#pragma once
#if !defined(SMARTHOMEBRIDGE_DEVICESONLY) && !defined(OPENBUS_MATTER)

#include "../HomeKitSdk/HomeKitSdk.h"
#include "KnxChannelDimmer.h"

class HomeKitDimmer : public DimmerBridge
{
    int device;
    HomeKit::Characteristic::On *power;
    HomeKit::Characteristic::Brightness *level;
    class ServiceImplementation : public HomeKit::Service::LightBulb
    {
        HomeKitDimmer* parent;
        virtual bool update() override
        {
            return parent->update();
        }
    public:
        ServiceImplementation(HomeKitDimmer* parent) : parent(parent)
        {
        }
    };
public:
    HomeKitDimmer(int device);
    virtual void setup(uint8_t _channelIndex) override;

    boolean update();
    virtual void setBrightness(uint8_t brightness) override;
};

#endif
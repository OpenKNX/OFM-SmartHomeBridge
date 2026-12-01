#pragma once
#if !defined(SMARTHOMEBRIDGE_DEVICESONLY) && !defined(OPENBUS_MATTER)

#include "../HomeKitSdk/HomeKitSdk.h"
#include "KnxChannelMedia.h"
#if 0
class HomeKitMedia : public MediaBridge
{
    int device;
    HomeKit::Characteristic::On *power;
    HomeKit::Characteristic::Brightness *level;
    class ServiceImplementation : public HomeKit::Service::LightBulb
    {
        HomeKitMedia* parent;
        virtual bool update() override
        {
            return parent->update();
        }
    public:
        ServiceImplementation(HomeKitMedia* parent) : parent(parent)
        {
        }
    };
public:
    HomeKitMedia(int device);
    virtual void setup(uint8_t _channelIndex) override;

    boolean update();
    virtual void setBrightness(uint8_t brightness) override;
};

#endif
#endif
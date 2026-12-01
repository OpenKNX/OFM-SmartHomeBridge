#pragma once
#if !defined(SMARTHOMEBRIDGE_DEVICESONLY) && !defined(OPENBUS_MATTER)

#include "../HomeKitSdk/HomeKitSdk.h"
#include "KnxChannelRGB.h"

class HomeKitRGB : public RGBBridge
{
    int device;
    HomeKit::Characteristic::On *power;
    HomeKit::Characteristic::Brightness *brighness;
    HomeKit::Characteristic::Saturation *saturation;
    HomeKit::Characteristic::Hue *hue;
    class ServiceImplementation : public HomeKit::Service::LightBulb
    {
        HomeKitRGB* parent;
        virtual bool update() override
        {
            return parent->update();
        }
    public:
        ServiceImplementation(HomeKitRGB* parent) : parent(parent)
        {
        }
    };
public:
    HomeKitRGB(int device);
    virtual void setup(uint8_t _channelIndex) override;

    boolean update();
    virtual void setRGB(uint32_t rgb) override;
    virtual void setPower(bool on) override;
};

#endif
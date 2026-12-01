#pragma once
#if !defined(SMARTHOMEBRIDGE_DEVICESONLY) && !defined(OPENBUS_MATTER)

#include "../HomeKitSdk/HomeKitSdk.h"
#include "KnxChannelSwitch.h"

class HomeKitSwitch : public SwitchBridge
{
    int device;
    HomeKit::Characteristic::On *power;
    class ServiceImplementationLightBulb : public HomeKit::Service::LightBulb
    {
        HomeKitSwitch* parent;
        bool update() override
        {
            return parent->update();
        }
    public:
        ServiceImplementationLightBulb(HomeKitSwitch* parent) : parent(parent)
        {
        }
    };
    class ServiceImplementationSwitch : public HomeKit::Service::Switch
    {
        HomeKitSwitch* parent;
        bool update() override
        {
            return parent->update();
        }
    public:
        ServiceImplementationSwitch(HomeKitSwitch* parent) : parent(parent)
        {
        }
    };
    class ServiceImplementationOutlet : public HomeKit::Service::Outlet
    {
        HomeKitSwitch* parent;
        bool update() override
        {
            return parent->update();
        }
    public:
        ServiceImplementationOutlet(HomeKitSwitch* parent) : parent(parent)
        {
        }
    };
public:
    HomeKitSwitch(int device);
    virtual void setup(uint8_t _channelIndex) override;

    boolean update();
    virtual void setPower(bool value) override;
};

#endif
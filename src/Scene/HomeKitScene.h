#pragma once
#if !defined(SMARTHOMEBRIDGE_DEVICESONLY) && !defined(OPENBUS_MATTER)

#include "../HomeKitSdk/HomeKitSdk.h"
#include "KnxChannelScene.h"

class HomeKitScene : public SceneBridge
{
    int device;
    HomeKit::Characteristic::On *power;
    class ServiceImplementationLightBulb : public HomeKit::Service::LightBulb
    {
        HomeKitScene* parent;
        bool update() override
        {
            return parent->update();
        }
    public:
        ServiceImplementationLightBulb(HomeKitScene* parent) : parent(parent)
        {
        }
    };
public:
    HomeKitScene(int device);
    virtual void setup(uint8_t _channelIndex) override;

    boolean update();
    virtual void setActivating(bool activating) override;
   
};

#endif
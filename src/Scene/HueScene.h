#pragma once
#if !defined(SMARTHOMEBRIDGE_DEVICESONLY) && !defined(OPENBUS_MATTER)

#include "HueBridge.h"
#include "KnxChannelScene.h"

class HueScene : public SceneBridge
{
    HueBridge* hueBridge;
    EspalexaDevice* espalexaDevice;
public:
    HueScene(HueBridge* bridge);
    virtual void setup(uint8_t _channelIndex) override;
    boolean update();
    virtual void setActivating(bool activating) override;
};

#endif
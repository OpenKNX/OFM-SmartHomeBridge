#pragma once
#if !defined(SMARTHOMEBRIDGE_DEVICESONLY) && defined(OPENBUS_MATTER)

#include "../MatterBridge.h"
#include "KnxChannelSwitch.h"

// Switch (10), socket (11) and switchable light (20 / light type 0) as Matter bridged device:
// On/Off Plug-in Unit (0x010A) for switch and socket, On/Off Light (0x0100) for the light.
class MatterSwitch : public SwitchBridge, public MatterBridgedDevice
{
    bool _light = false;
    bool _power = false; // KNX state (last value sent to or received from KNX)
protected:
    void setup(uint8_t _channelIndex) override;
    uint32_t matterDeviceTypeId() override;
    esp_err_t addDeviceType(esp_matter::endpoint_t* endpoint) override;
    bool isKnxAttribute(uint32_t clusterId, uint32_t attributeId) override;
    bool processPending() override;
    void pushState() override;
public:
    MatterSwitch(MatterBridge* bridge, uint8_t channelIndex);
    ~MatterSwitch();
    const char* matterTypeName() override;
    void setPower(bool on) override;
};

#endif

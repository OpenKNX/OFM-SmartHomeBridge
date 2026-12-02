#pragma once
#if !defined(SMARTHOMEBRIDGE_DEVICESONLY) && defined(OPENBUS_MATTER)

#include "../MatterBridge.h"
#include "KnxChannelScene.h"

// Scene (40) as Matter bridged device: On/Off Plug-in Unit (0x010A). On activates the KNX scene; the channel
// reports the activation and about one second later the end (setActivating), OnOff follows it (like Hue).
// Off from the controller does nothing.
class MatterScene : public SceneBridge, public MatterBridgedDevice
{
    bool _activating = false;
protected:
    void setup(uint8_t _channelIndex) override;
    uint32_t matterDeviceTypeId() override;
    esp_err_t addDeviceType(esp_matter::endpoint_t* endpoint) override;
    bool isKnxAttribute(uint32_t clusterId, uint32_t attributeId) override;
    bool processPending() override;
    void pushState() override;
public:
    MatterScene(MatterBridge* bridge, uint8_t channelIndex);
    ~MatterScene();
    const char* matterTypeName() override;
    void setActivating(bool activating) override;
};

#endif

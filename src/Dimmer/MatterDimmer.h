#pragma once
#if !defined(SMARTHOMEBRIDGE_DEVICESONLY) && defined(OPENBUS_MATTER)

#include "../MatterBridge.h"
#include "KnxChannelDimmer.h"
#include "../MatterConvert.h"

// Dimmable light (20 / light type 1) as Matter bridged device: Dimmable Light (0x0101), OnOff + LevelControl.
// KNX brightness 0 % is OnOff = false, the level keeps the last brightness (Matter lighting behaviour).
class MatterDimmer : public DimmerBridge, public MatterBridgedDevice
{
    uint8_t _brightness = 0;                      // KNX state in % (0 = off)
    uint8_t _lastLevel = MatterConvert::LevelMax; // Matter level of the KNX state, kept while switched off
protected:
    void setup(uint8_t _channelIndex) override;
    uint32_t matterDeviceTypeId() override;
    esp_err_t addDeviceType(esp_matter::endpoint_t* endpoint) override;
    bool isKnxAttribute(uint32_t clusterId, uint32_t attributeId) override;
    bool processPending() override;
    void pushState() override;
    // LevelControl changes the level in timer ticks (On, Off, transitions): wait for the final state
    uint32_t settleTimeMs() override { return 150; }
public:
    MatterDimmer(MatterBridge* bridge, uint8_t channelIndex);
    ~MatterDimmer();
    const char* matterTypeName() override;
    void setBrightness(uint8_t brightness) override;
};

#endif

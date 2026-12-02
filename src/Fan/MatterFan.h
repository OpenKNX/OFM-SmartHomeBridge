#pragma once
#if !defined(SMARTHOMEBRIDGE_DEVICESONLY) && defined(OPENBUS_MATTER)

#include "../MatterBridge.h"
#include "KnxChannelFan.h"

// Fan (80) as Matter bridged device: Fan (0x002B), FanControl without speeds.
// FanModeSequence Off/High (Off/High/Auto with the ETS automatic function). KNX on = FanMode High
// (PercentSetting 100), off = Off, automatic = Auto. A controller that writes PercentSetting > 0 switches on.
class MatterFanDevice : public FanBridge, public MatterBridgedDevice
{
    bool _autoSupported = false;
    bool _power = false;
    bool _automatic = false;
    uint8_t _knownMode = 0;     // FanMode known to the bridge
    uint8_t _knownPercent = 0;  // PercentSetting known to the bridge (255 = null)
    void updateState();
protected:
    void setup(uint8_t _channelIndex) override;
    uint32_t matterDeviceTypeId() override;
    uint8_t matterVariant() override { return _autoSupported ? 1 : 0; } // fan mode sequence with Auto
    esp_err_t addDeviceType(esp_matter::endpoint_t* endpoint) override;
    bool isKnxAttribute(uint32_t clusterId, uint32_t attributeId) override;
    bool processPending() override;
    void pushState() override;
    // FanMode and PercentSetting change together (server logic)
    uint32_t settleTimeMs() override { return 100; }
public:
    MatterFanDevice(MatterBridge* bridge, uint8_t channelIndex);
    ~MatterFanDevice();
    const char* matterTypeName() override;
    void setAutomatic(bool automatic) override;
    void setPower(bool on) override;
};

#endif

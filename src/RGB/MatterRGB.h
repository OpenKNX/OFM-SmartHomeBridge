#pragma once
#if !defined(SMARTHOMEBRIDGE_DEVICESONLY) && defined(OPENBUS_MATTER)

#include "../MatterBridge.h"
#include "KnxChannelRGB.h"
#include "../MatterConvert.h"

// RGB light (20 / light type 2) as Matter bridged device: Extended Color Light (0x010D), OnOff + LevelControl +
// ColorControl (hue/saturation, x/y and color temperature; the device type requires x/y and color temperature).
// Matter color (in the current ColorMode) and level -> one KNX RGB value (brightness is part of the RGB value).
// KNX RGB -> hue/saturation + level (and x/y for controllers that use x/y).
class MatterRGB : public RGBBridge, public MatterBridgedDevice
{
    bool _power = false;
    uint32_t _rgb = 0xFFFFFF; // last KNX RGB value (not 0)
protected:
    void setup(uint8_t _channelIndex) override;
    uint32_t matterDeviceTypeId() override;
    esp_err_t addDeviceType(esp_matter::endpoint_t* endpoint) override;
    bool isKnxAttribute(uint32_t clusterId, uint32_t attributeId) override;
    bool processPending() override;
    void pushState() override;
    // color commands change several attributes and LevelControl works in timer ticks
    uint32_t settleTimeMs() override { return 200; }
public:
    MatterRGB(MatterBridge* bridge, uint8_t channelIndex);
    ~MatterRGB();
    const char* matterTypeName() override;
    void setRGB(uint32_t rgb) override;
    void setPower(bool on) override;
};

#endif

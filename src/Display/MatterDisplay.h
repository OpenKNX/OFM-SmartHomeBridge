#pragma once
#if !defined(SMARTHOMEBRIDGE_DEVICESONLY) && defined(OPENBUS_MATTER)

#include "../MatterBridge.h"
#include "KnxChannelDisplay.h"
#include "../MatterConvert.h"

// Display channel (60..62) as Matter bridged sensor, read only:
//  temperature -> Temperature Sensor (0x0302), MeasuredValue in 0.01 °C
//  humidity    -> Humidity Sensor (0x0307), MeasuredValue in 0.01 %
//  lux         -> Light Sensor (0x0106), MeasuredValue = 10000 * log10(lux) + 1
// Other display types (rain, wind, text, ...) have no Matter device type and are not exported (as in HomeKit),
// MatterBridge::createDisplay() checks isSupported(). Invalid values set MeasuredValue to null.
class MatterDisplay : public DeviceBridge, public MatterBridgedDevice
{
    DisplayType _type;
    double _value = NAN;
protected:
    void setup(uint8_t _channelIndex) override;
    uint32_t matterDeviceTypeId() override;
    esp_err_t addDeviceType(esp_matter::endpoint_t* endpoint) override;
    bool isKnxAttribute(uint32_t clusterId, uint32_t attributeId) override { return false; }
    bool processPending() override { return true; }
    void pushState() override;
public:
    static bool isSupported(DisplayType type);
    MatterDisplay(MatterBridge* bridge, uint8_t channelIndex, DisplayType type);
    ~MatterDisplay();
    const char* matterTypeName() override;
    void setValue(double value) override;
    void setValue(const char* value) override {}
};

#endif

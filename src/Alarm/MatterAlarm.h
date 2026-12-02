#pragma once
#if !defined(SMARTHOMEBRIDGE_DEVICESONLY) && defined(OPENBUS_MATTER)

#include "../MatterBridge.h"
#include "KnxChannelAlarm.h"

// Alarm channel (70) as Matter bridged sensor, read only:
//  contact             -> Contact Sensor (0x0015), BooleanState StateValue = true when the contact is closed.
//                         KNX "detected" (alarm) is the open contact (as HomeKit: CONTACT_NOT_DETECTED), so
//                         StateValue = !detected.
//  motion / occupancy  -> Occupancy Sensor (0x0107), Occupancy bit 0 (feature PIR / Other)
//  leak                -> Water Leak Detector (0x0043), StateValue = detected
//  smoke / CO          -> Smoke CO Alarm (0x0076), feature Smoke resp. CO: SmokeState / COState Critical, ExpressedState
//  CO2                 -> Air Quality Sensor (0x002C): AirQuality Poor while detected, else Good (no ppm value in KNX)
namespace chip::app::Clusters::AirQuality
{
class Instance;
}

// Contact and water leak (BooleanState) and CO2 (AirQuality) are code-driven clusters in connectedhomeip: their
// state is not the esp-matter attribute storage, setDetected() updates the cluster object of the endpoint.
class MatterAlarm : public AlarmBridge, public MatterBridgedDevice
{
    AlarmType _type;
    bool _detected = false;
    chip::app::Clusters::AirQuality::Instance* _airQuality = nullptr; // CO2: created when the endpoint is enabled
    void updateBooleanState(bool value);
    void updateAirQuality(bool poor);
protected:
    void setup(uint8_t _channelIndex) override;
    uint32_t matterDeviceTypeId() override;
    uint8_t matterVariant() override { return (uint8_t)_type; } // motion / occupancy, smoke / CO
    esp_err_t addDeviceType(esp_matter::endpoint_t* endpoint) override;
    bool isKnxAttribute(uint32_t clusterId, uint32_t attributeId) override { return false; }
    bool processPending() override { return true; }
    void pushState() override;
public:
    MatterAlarm(MatterBridge* bridge, uint8_t channelIndex, AlarmType type);
    ~MatterAlarm();
    const char* matterTypeName() override;
    void setDetected(bool detected) override;
};

#endif

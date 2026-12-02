#pragma once
#if !defined(SMARTHOMEBRIDGE_DEVICESONLY) && defined(OPENBUS_MATTER)

#include "../MatterBridge.h"
#include "KnxChannelDoorWindow.h"
#include "../MatterConvert.h"

// Window (90), door (91) and garage door (92) as Matter bridged device: Window Covering (0x0202) with Lift and
// PositionAwareLift. The Closure device types of Matter 1.5 are not used: the Closure clusters are disabled in the
// sdkconfig and the controller support is unclear (Konzept chapter 5, story M2.9).
// KNX position is inverted to the blinds: 100 % = open = Matter 0, 0 % = closed = Matter 10000.
// Obstruction detection has no attribute in Window Covering, it is not exported.
class MatterDoorWindow : public DoorWindowBridge, public MatterBridgedDevice
{
    uint8_t _type = 90;                                     // ParamBRI_CHDeviceType
    uint8_t _position = 0;                                  // KNX position feedback in % (0 = closed)
    DoorWindowMoveState _movement = DoorWindowMoveStateHold;
    uint16_t _liftTarget = 10000;                           // TargetPositionLiftPercent100ths known to the bridge
    void updateOperationalStatus();
protected:
    void setup(uint8_t _channelIndex) override;
    uint32_t matterDeviceTypeId() override;
    esp_err_t addDeviceType(esp_matter::endpoint_t* endpoint) override;
    bool isKnxAttribute(uint32_t clusterId, uint32_t attributeId) override;
    bool processPending() override;
    void pushState() override;
public:
    MatterDoorWindow(MatterBridge* bridge, uint8_t channelIndex);
    ~MatterDoorWindow();
    const char* matterTypeName() override;
    void setPosition(uint8_t position) override;
    void setMovement(DoorWindowMoveState movement) override;
    void setObstructionDetected(bool obstructionDetected) override;
};

#endif

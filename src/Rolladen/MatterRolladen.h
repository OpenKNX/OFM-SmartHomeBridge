#pragma once
#if !defined(SMARTHOMEBRIDGE_DEVICESONLY) && defined(OPENBUS_MATTER)

#include "../MatterBridge.h"
#include "KnxChannelRolladen.h"
#include "../MatterConvert.h"

// Roller shutter (31) and awning (32) as Matter bridged device: Window Covering (0x0202) with Lift and
// PositionAwareLift. KNX position 0 % = open = Matter 0, 100 % = closed = Matter 10000 (Percent100ths).
// The commands (UpOrOpen, DownOrClose, StopMotion, GoToLiftPercentage) are handled by the CHIP window covering
// server, it sets TargetPositionLiftPercent100ths. StopMotion sets the target to the current position.
class MatterRolladen : public RolladenBridge, public MatterBridgedDevice
{
protected:
    uint8_t _position = 0;                  // KNX position feedback in %
    MoveState _movement = MoveStateHold;    // KNX movement feedback
    uint16_t _liftTarget = 0;               // TargetPositionLiftPercent100ths known to the bridge
    void setup(uint8_t _channelIndex) override;
    uint32_t matterDeviceTypeId() override;
    esp_err_t addDeviceType(esp_matter::endpoint_t* endpoint) override;
    bool isKnxAttribute(uint32_t clusterId, uint32_t attributeId) override;
    bool processPending() override;
    void pushState() override;
    // Window Covering Type / EndProductType and the tilt feature (Jalousie)
    virtual uint8_t coveringType();
    virtual uint8_t endProductType();
    virtual bool hasTilt() { return false; }
    void updateOperationalStatus();
public:
    MatterRolladen(MatterBridge* bridge, uint8_t channelIndex);
    ~MatterRolladen();
    const char* matterTypeName() override;
    void setPosition(uint8_t position) override;
    void setMovement(MoveState movement) override;
};

#endif

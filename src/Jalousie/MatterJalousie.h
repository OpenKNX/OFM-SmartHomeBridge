#pragma once
#if !defined(SMARTHOMEBRIDGE_DEVICESONLY) && defined(OPENBUS_MATTER)

#include "../Rolladen/MatterRolladen.h"
#include "KnxChannelJalousie.h"

// Venetian blind (30) as Matter bridged device: Window Covering (0x0202) with Lift and Tilt (both position aware).
// KNX slat position 0..100 % = TiltPercent100ths 0..10000 (0 = open).
class MatterJalousie : public MatterRolladen
{
    uint8_t _slatPosition = 0; // KNX slat position feedback in %
    uint16_t _tiltTarget = 0;  // TargetPositionTiltPercent100ths known to the bridge
protected:
    uint8_t coveringType() override;
    uint8_t endProductType() override;
    bool hasTilt() override { return true; }
    bool processPending() override;
    void pushState() override;
public:
    MatterJalousie(MatterBridge* bridge, uint8_t channelIndex);
    const char* matterTypeName() override;
    void setSlatPosition(uint8_t slatPosition) override;
    void setMovement(MoveState movement) override;
};

#endif

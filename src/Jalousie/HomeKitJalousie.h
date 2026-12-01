#pragma once
#if !defined(SMARTHOMEBRIDGE_DEVICESONLY) && !defined(OPENBUS_MATTER)

#include "../HomeKitSdk/HomeKitSdk.h"
#include "KnxChannelJalousie.h"
#include "../Rolladen/HomeKitRolladen.h"

class HomeKitJalousie : public HomeKitRolladen
{
    const static int NoReceivedTargetAngle = 255;
private:
    HomeKit::Characteristic::CurrentHorizontalTiltAngle *currentHorizontalTiltAngle;
    HomeKit::Characteristic::TargetHorizontalTiltAngle *targetHorizontalTiltAngle;
    int receivedTargetAngle = NoReceivedTargetAngle;
public:
    HomeKitJalousie(int device);
    virtual void setup(uint8_t _channelIndex) override;
 
    virtual boolean update() override;
    virtual void setSlatPosition(uint8_t slatPosition) override;
    virtual void setMovement(MoveState movement) override;
};

#endif
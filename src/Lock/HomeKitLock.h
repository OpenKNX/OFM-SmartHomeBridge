#pragma once
#if !defined(SMARTHOMEBRIDGE_DEVICESONLY) && !defined(OPENBUS_MATTER)

#include "../HomeKitSdk/HomeKitSdk.h"
#include "KnxChannelLock.h"

class HomeKitLock : public LockBridge
{
    int device;
    bool _locked = false;
    bool _blocked = false;
    bool _unlocking = false;
    bool _locking = false;
    bool _targetStateInitialized = false;
    volatile bool _ignoreUpdate = false;
    HomeKit::Characteristic::LockCurrentState *lockCurrentState;
    HomeKit::Characteristic::LockTargetState *lockTargetState;
   
    class ServiceImplementationLock : public HomeKit::Service::LockMechanism
    {
        HomeKitLock* parent;
        bool update() override
        {
            return parent->update();
        }
    public:
        ServiceImplementationLock(HomeKitLock* parent) : parent(parent)
        {
        }
    };
    void updateState();
    void updateTargetState(HomeKit::Characteristic::LockTargetState::Value_t targetState);
public:
    HomeKitLock(int device);
    virtual void setup(uint8_t _channelIndex) override;

    boolean update();
    virtual void setLocked(bool locked) override;
    virtual void setBlocked(bool blocked) override;
    virtual void setUnlocking(bool unlocking) override;
    virtual void setLocking(bool locking) override;
};

#endif
#pragma once
#if !defined(SMARTHOMEBRIDGE_DEVICESONLY) && defined(OPENBUS_MATTER)

#include "../MatterBridge.h"
#include "KnxChannelLock.h"

// Lock (12) as Matter bridged device: Door Lock (0x000A) without PIN, users and schedules.
// LockState: locked -> Locked, unlocked -> Unlocked, blocked -> NotFullyLocked. Matter has no locking / unlocking
// state, the state changes with the KNX feedback.
// LockDoor / UnlockDoor are handled by the CHIP door lock server, it calls emberAfPluginDoorLockOnDoorLockCommand /
// ...UnlockCommand (MatterLock.cpp, CHIP task). They mark the device, processPending() sends the KNX command.
class MatterLock : public LockBridge, public MatterBridgedDevice
{
    bool _locked = false;
    bool _blocked = false;
    volatile uint8_t _request = 0; // set in the CHIP task: 1 = lock, 2 = unlock
protected:
    void setup(uint8_t _channelIndex) override;
    uint32_t matterDeviceTypeId() override;
    esp_err_t addDeviceType(esp_matter::endpoint_t* endpoint) override;
    bool isKnxAttribute(uint32_t clusterId, uint32_t attributeId) override { return false; }
    bool processPending() override;
    void pushState() override;
    void updateState();
public:
    // CHIP task: LockDoor / UnlockDoor for an endpoint, false when no lock has this endpoint
    static bool requestLock(uint16_t endpointId, bool lock);
    MatterLock(MatterBridge* bridge, uint8_t channelIndex);
    ~MatterLock();
    const char* matterTypeName() override;
    void setLocked(bool lock) override;
    void setBlocked(bool blocked) override;
    void setUnlocking(bool unlocking) override {}
    void setLocking(bool locking) override {}
};

#endif

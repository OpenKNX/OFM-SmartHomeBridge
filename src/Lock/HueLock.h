#pragma once
#if !defined(SMARTHOMEBRIDGE_DEVICESONLY) && !defined(OPENBUS_MATTER)

#include "HueBridge.h"
#include "KnxChannelLock.h"

class HueLock : public LockBridge
{
    HueBridge* hueBridge;
    EspalexaDevice* espalexaDevice;
public:
    HueLock(HueBridge* bridge);
    virtual void setup(uint8_t _channelIndex) override;
    boolean update();
    virtual void setLocked(bool locked) override;
    virtual void setBlocked(bool blocked) override;
    virtual void setUnlocking(bool unlocking) override;
    virtual void setLocking(bool locking) override;
};

#endif
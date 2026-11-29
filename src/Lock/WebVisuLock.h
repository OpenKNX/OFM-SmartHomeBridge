#pragma once
#ifndef SMARTHOMEBRIDGE_DEVICESONLY

#include "KnxChannelLock.h"
#include "../WebVisuWidgetBase.h"

class WebVisuLock : public LockBridge, public WebVisuWidgetBase
{
  public:
    explicit WebVisuLock(WebVisuBridge* webVisuBridge) : WebVisuWidgetBase(webVisuBridge) {}

    virtual void setLocked(bool lock) override;
    virtual void setBlocked(bool lock) override;
    virtual void setUnlocking(bool unlocking) override;
    virtual void setLocking(bool locking) override;
    virtual uint8_t webVisuKind() const override { return WebVisuProtocol::KindLock; }
    virtual size_t webVisuEncodeState(uint8_t* buf, size_t maxLen) const override;
    virtual bool webVisuCommand(uint8_t op, const uint8_t* args, size_t len) override;

  private:
    uint8_t _bits = 0; // 1 locked, 2 blocked, 4 unlocking, 8 locking

    void setBit(uint8_t bit, bool value);
};

#endif

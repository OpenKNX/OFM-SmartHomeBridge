#pragma once
#ifndef SMARTHOMEBRIDGE_DEVICESONLY

#include "KnxChannelRolladen.h"
#include "../WebVisuWidgetBase.h"

class WebVisuRolladen : public RolladenBridge, public WebVisuWidgetBase
{
  public:
    explicit WebVisuRolladen(WebVisuBridge* webVisuBridge) : WebVisuWidgetBase(webVisuBridge) {}

    virtual void setPosition(uint8_t position) override;
    virtual void setMovement(MoveState movement) override;
    virtual uint8_t webVisuKind() const override { return WebVisuProtocol::KindRolladen; }
    virtual size_t webVisuEncodeState(uint8_t* buf, size_t maxLen) const override;
    virtual bool webVisuCommand(uint8_t op, const uint8_t* args, size_t len) override;

  protected:
    uint8_t _position = 0;
    uint8_t _movement = MoveStateHold;
};

#endif

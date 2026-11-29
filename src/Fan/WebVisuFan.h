#pragma once
#ifndef SMARTHOMEBRIDGE_DEVICESONLY

#include "KnxChannelFan.h"
#include "../WebVisuWidgetBase.h"

class WebVisuFan : public FanBridge, public WebVisuWidgetBase
{
  public:
    explicit WebVisuFan(WebVisuBridge* webVisuBridge) : WebVisuWidgetBase(webVisuBridge) {}

    virtual void setAutomatic(bool automatic) override;
    virtual void setPower(bool on) override;
    virtual uint8_t webVisuKind() const override { return WebVisuProtocol::KindFan; }
    virtual size_t webVisuEncodeState(uint8_t* buf, size_t maxLen) const override;
    virtual bool webVisuCommand(uint8_t op, const uint8_t* args, size_t len) override;

  private:
    bool _power = false;
    bool _automatic = false;
};

#endif

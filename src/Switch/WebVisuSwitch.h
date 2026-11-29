#pragma once
#ifndef SMARTHOMEBRIDGE_DEVICESONLY

#include "KnxChannelSwitch.h"
#include "../WebVisuWidgetBase.h"

class WebVisuSwitch : public SwitchBridge, public WebVisuWidgetBase
{
  public:
    explicit WebVisuSwitch(WebVisuBridge* webVisuBridge) : WebVisuWidgetBase(webVisuBridge) {}

    virtual void setPower(bool on) override;
    virtual uint8_t webVisuKind() const override { return WebVisuProtocol::KindSwitch; }
    virtual bool webVisuCommand(uint8_t op, const uint8_t* args, size_t len) override;

  private:
    bool _power = false;
};

#endif

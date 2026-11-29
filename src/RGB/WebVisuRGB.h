#pragma once
#ifndef SMARTHOMEBRIDGE_DEVICESONLY

#include "KnxChannelRGB.h"
#include "../WebVisuWidgetBase.h"

class WebVisuRGB : public RGBBridge, public WebVisuWidgetBase
{
  public:
    explicit WebVisuRGB(WebVisuBridge* webVisuBridge) : WebVisuWidgetBase(webVisuBridge) {}

    virtual void setRGB(uint32_t rgb) override;
    virtual void setPower(bool on) override;
    virtual uint8_t webVisuKind() const override { return WebVisuProtocol::KindRGB; }
    virtual size_t webVisuEncodeState(uint8_t* buf, size_t maxLen) const override;
    virtual bool webVisuCommand(uint8_t op, const uint8_t* args, size_t len) override;

  private:
    uint32_t _rgb = 0;
    bool _power = false;
};

#endif

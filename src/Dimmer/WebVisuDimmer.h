#pragma once
#ifndef SMARTHOMEBRIDGE_DEVICESONLY

#include "KnxChannelDimmer.h"
#include "../WebVisuWidgetBase.h"

class WebVisuDimmer : public DimmerBridge, public WebVisuWidgetBase
{
  public:
    explicit WebVisuDimmer(WebVisuBridge* webVisuBridge) : WebVisuWidgetBase(webVisuBridge) {}

    virtual void setBrightness(uint8_t brightness) override;
    virtual uint8_t webVisuKind() const override { return WebVisuProtocol::KindDimmer; }
    virtual size_t webVisuEncodeState(uint8_t* buf, size_t maxLen) const override;
    virtual bool webVisuCommand(uint8_t op, const uint8_t* args, size_t len) override;

  private:
    uint8_t _brightness = 0;
};

#endif

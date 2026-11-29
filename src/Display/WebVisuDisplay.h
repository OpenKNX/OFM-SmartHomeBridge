#pragma once
#ifndef SMARTHOMEBRIDGE_DEVICESONLY

#include "KnxChannelDisplay.h"
#include "../WebVisuWidgetBase.h"

class WebVisuDisplay : public DeviceBridge, public WebVisuWidgetBase
{
  public:
    explicit WebVisuDisplay(WebVisuBridge* webVisuBridge) : WebVisuWidgetBase(webVisuBridge) {}

    // The value text comes from the channel
    virtual void setValue(double value) override { webVisuChanged(_channel); }
    virtual void setValue(const char* value) override { webVisuChanged(_channel); }
    virtual uint8_t webVisuKind() const override { return WebVisuProtocol::KindDisplay; }
};

#endif

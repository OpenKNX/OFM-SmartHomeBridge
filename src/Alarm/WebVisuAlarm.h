#pragma once
#ifndef SMARTHOMEBRIDGE_DEVICESONLY

#include "KnxChannelAlarm.h"
#include "../WebVisuWidgetBase.h"

class WebVisuAlarm : public AlarmBridge, public WebVisuWidgetBase
{
  public:
    explicit WebVisuAlarm(WebVisuBridge* webVisuBridge) : WebVisuWidgetBase(webVisuBridge) {}

    virtual void setDetected(bool detected) override;
    virtual uint8_t webVisuKind() const override { return WebVisuProtocol::KindAlarm; }
    virtual size_t webVisuEncodeState(uint8_t* buf, size_t maxLen) const override;

  private:
    bool _detected = false;
};

#endif

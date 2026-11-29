#pragma once
#ifndef SMARTHOMEBRIDGE_DEVICESONLY

#include "KnxChannelJalousie.h"
#include "../Rolladen/WebVisuRolladen.h"

class WebVisuJalousie : public WebVisuRolladen
{
  public:
    explicit WebVisuJalousie(WebVisuBridge* webVisuBridge) : WebVisuRolladen(webVisuBridge) {}

    virtual void setSlatPosition(uint8_t slatPosition) override;
    virtual uint8_t webVisuKind() const override { return WebVisuProtocol::KindJalousie; }
    virtual size_t webVisuEncodeState(uint8_t* buf, size_t maxLen) const override;
    virtual bool webVisuCommand(uint8_t op, const uint8_t* args, size_t len) override;

  private:
    uint8_t _slatPosition = 0;
};

#endif

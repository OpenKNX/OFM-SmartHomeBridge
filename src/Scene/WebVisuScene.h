#pragma once
#ifndef SMARTHOMEBRIDGE_DEVICESONLY

#include "KnxChannelScene.h"
#include "../WebVisuWidgetBase.h"

class WebVisuScene : public SceneBridge, public WebVisuWidgetBase
{
  public:
    explicit WebVisuScene(WebVisuBridge* webVisuBridge) : WebVisuWidgetBase(webVisuBridge) {}

    virtual void setActivating(bool activating) override;
    virtual uint8_t webVisuKind() const override { return WebVisuProtocol::KindScene; }
    virtual size_t webVisuEncodeState(uint8_t* buf, size_t maxLen) const override;
    virtual bool webVisuCommand(uint8_t op, const uint8_t* args, size_t len) override;

  private:
    bool _activating = false;
};

#endif

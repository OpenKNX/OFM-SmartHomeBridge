#pragma once
#ifndef SMARTHOMEBRIDGE_DEVICESONLY

#include "KnxChannelDoorWindow.h"
#include "../WebVisuWidgetBase.h"

class WebVisuDoorWindow : public DoorWindowBridge, public WebVisuWidgetBase
{
  public:
    explicit WebVisuDoorWindow(WebVisuBridge* webVisuBridge) : WebVisuWidgetBase(webVisuBridge) {}

    virtual void setPosition(uint8_t position) override;
    virtual void setMovement(DoorWindowMoveState movement) override;
    virtual void setObstructionDetected(bool obstructionDetected) override;
    virtual uint8_t webVisuKind() const override { return WebVisuProtocol::KindDoorWindow; }
    virtual size_t webVisuEncodeState(uint8_t* buf, size_t maxLen) const override;
    virtual bool webVisuCommand(uint8_t op, const uint8_t* args, size_t len) override;

  private:
    uint8_t _position = 0;
    uint8_t _movement = DoorWindowMoveStateHold;
    bool _obstructionDetected = false;
};

#endif

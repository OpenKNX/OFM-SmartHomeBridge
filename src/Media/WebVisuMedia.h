#pragma once
#ifndef SMARTHOMEBRIDGE_DEVICESONLY

#include "KnxChannelMedia.h"
#include "../WebVisuWidgetBase.h"

class WebVisuMedia : public MediaBridge, public WebVisuWidgetBase
{
  public:
    explicit WebVisuMedia(WebVisuBridge* webVisuBridge) : WebVisuWidgetBase(webVisuBridge) {}

    virtual ~WebVisuMedia();
    virtual void setPlay(bool play) override;
    virtual void setVolume(uint8_t volume) override;
    virtual void setTitle(const char* text) override;
    virtual uint8_t webVisuKind() const override { return WebVisuProtocol::KindMedia; }
    virtual size_t webVisuEncodeState(uint8_t* buf, size_t maxLen) const override;
    virtual bool webVisuCommand(uint8_t op, const uint8_t* args, size_t len) override;

  private:
    bool _play = false;
    uint8_t _volume = 0;
    char* _title = nullptr; // HS_MALLOC
};

#endif

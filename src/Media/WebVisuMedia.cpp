#ifndef SMARTHOMEBRIDGE_DEVICESONLY

#include "WebVisuMedia.h"

#include <cstring>

#include "../MemoryAllocator.h"

// The title is the only text kept here; longer titles are cut
static constexpr size_t MAX_TITLE = 64;

WebVisuMedia::~WebVisuMedia()
{
    free(_title);
}

void WebVisuMedia::setPlay(bool play)
{
    _play = play;
    webVisuChanged(_channel);
}

void WebVisuMedia::setVolume(uint8_t volume)
{
    _volume = volume;
    webVisuChanged(_channel);
}

void WebVisuMedia::setTitle(const char* text)
{
    if (text == nullptr)
        text = "";
    if (_title == nullptr)
    {
        _title = (char*)HS_MALLOC(MAX_TITLE + 1);
        if (_title == nullptr)
            return;
    }
    size_t len = strnlen(text, MAX_TITLE);
    // do not cut inside an UTF-8 sequence
    while (len > 0 && len == MAX_TITLE && ((uint8_t)text[len] & 0xC0) == 0x80)
        len--;
    memcpy(_title, text, len);
    _title[len] = 0;
    webVisuChanged(_channel);
}

size_t WebVisuMedia::webVisuEncodeState(uint8_t* buf, size_t maxLen) const
{
    if (maxLen < 2)
        return 0;
    buf[0] = _play ? 1 : 0;
    buf[1] = _volume;
    size_t titleLen = _title != nullptr ? strlen(_title) : 0;
    if (titleLen > maxLen - 2)
        titleLen = maxLen - 2;
    if (titleLen > 0)
        memcpy(buf + 2, _title, titleLen);
    return 2 + titleLen;
}

bool WebVisuMedia::webVisuCommand(uint8_t op, const uint8_t* args, size_t len)
{
    if (_channel == nullptr)
        return false;
    switch (op)
    {
        case WebVisuProtocol::OpPlay:
            if (len < 1)
                return false;
            _channel->commandPlay(this, args[0] != 0);
            return true;
        case WebVisuProtocol::OpLevel:
            if (len < 1)
                return false;
            _channel->commandVolume(this, clampPercent(args[0]));
            return true;
        case WebVisuProtocol::OpNext:
            _channel->commandNext(this);
            return true;
        case WebVisuProtocol::OpPrevious:
            _channel->commandPrevious(this);
            return true;
    }
    return false;
}

#endif

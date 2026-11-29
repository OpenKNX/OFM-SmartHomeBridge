#ifndef SMARTHOMEBRIDGE_DEVICESONLY

#include "WebVisuDimmer.h"

void WebVisuDimmer::setBrightness(uint8_t brightness)
{
    _brightness = brightness;
    webVisuChanged(_channel);
}

size_t WebVisuDimmer::webVisuEncodeState(uint8_t* buf, size_t maxLen) const
{
    if (maxLen < 1)
        return 0;
    buf[0] = _brightness;
    return 1;
}

bool WebVisuDimmer::webVisuCommand(uint8_t op, const uint8_t* args, size_t len)
{
    if (_channel == nullptr || len < 1)
        return false;
    if (op == WebVisuProtocol::OpPower)
        _channel->commandPower(this, args[0] != 0);
    else if (op == WebVisuProtocol::OpLevel)
        _channel->commandBrightness(this, clampPercent(args[0]));
    else
        return false;
    return true;
}

#endif

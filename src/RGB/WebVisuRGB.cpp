#ifndef SMARTHOMEBRIDGE_DEVICESONLY

#include "WebVisuRGB.h"

void WebVisuRGB::setRGB(uint32_t rgb)
{
    _rgb = rgb;
    webVisuChanged(_channel);
}

void WebVisuRGB::setPower(bool on)
{
    _power = on;
    webVisuChanged(_channel);
}

size_t WebVisuRGB::webVisuEncodeState(uint8_t* buf, size_t maxLen) const
{
    if (maxLen < 4)
        return 0;
    buf[0] = _power ? 1 : 0;
    buf[1] = (uint8_t)(_rgb >> 16);
    buf[2] = (uint8_t)(_rgb >> 8);
    buf[3] = (uint8_t)_rgb;
    return 4;
}

bool WebVisuRGB::webVisuCommand(uint8_t op, const uint8_t* args, size_t len)
{
    if (_channel == nullptr)
        return false;
    if (op == WebVisuProtocol::OpPower && len >= 1)
        _channel->commandPower(this, args[0] != 0);
    else if (op == WebVisuProtocol::OpRGB && len >= 3)
        _channel->commandRGB(this, ((uint32_t)args[0] << 16) | ((uint32_t)args[1] << 8) | args[2]);
    else
        return false;
    return true;
}

#endif

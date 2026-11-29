#ifndef SMARTHOMEBRIDGE_DEVICESONLY

#include "WebVisuFan.h"

void WebVisuFan::setAutomatic(bool automatic)
{
    _automatic = automatic;
    webVisuChanged(_channel);
}

void WebVisuFan::setPower(bool on)
{
    _power = on;
    webVisuChanged(_channel);
}

size_t WebVisuFan::webVisuEncodeState(uint8_t* buf, size_t maxLen) const
{
    if (maxLen < 2)
        return 0;
    buf[0] = _power ? 1 : 0;
    buf[1] = _automatic ? 1 : 0;
    return 2;
}

bool WebVisuFan::webVisuCommand(uint8_t op, const uint8_t* args, size_t len)
{
    if (_channel == nullptr || len < 1)
        return false;
    if (op == WebVisuProtocol::OpPower)
        _channel->commandPower(this, args[0] != 0);
    else if (op == WebVisuProtocol::OpAutomatic)
        _channel->commandAutomatic(this, args[0] != 0);
    else
        return false;
    return true;
}

#endif

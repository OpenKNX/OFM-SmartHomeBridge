#ifndef SMARTHOMEBRIDGE_DEVICESONLY

#include "WebVisuSwitch.h"

void WebVisuSwitch::setPower(bool on)
{
    _power = on;
    webVisuChanged(_channel);
}

bool WebVisuSwitch::webVisuCommand(uint8_t op, const uint8_t* args, size_t len)
{
    if (_channel == nullptr || op != WebVisuProtocol::OpPower || len < 1)
        return false;
    _channel->commandPower(this, args[0] != 0);
    return true;
}

#endif

#ifndef SMARTHOMEBRIDGE_DEVICESONLY

#include "WebVisuJalousie.h"

void WebVisuJalousie::setSlatPosition(uint8_t slatPosition)
{
    _slatPosition = slatPosition;
    webVisuChanged(_channel);
}

size_t WebVisuJalousie::webVisuEncodeState(uint8_t* buf, size_t maxLen) const
{
    const size_t used = WebVisuRolladen::webVisuEncodeState(buf, maxLen);
    if (used == 0 || maxLen < used + 1)
        return used;
    buf[used] = _slatPosition;
    return used + 1;
}

bool WebVisuJalousie::webVisuCommand(uint8_t op, const uint8_t* args, size_t len)
{
    if (op != WebVisuProtocol::OpSlat)
        return WebVisuRolladen::webVisuCommand(op, args, len);
    if (_channel == nullptr || len < 1)
        return false;
    _channel->commandSlatPosition(this, clampPercent(args[0]));
    return true;
}

#endif

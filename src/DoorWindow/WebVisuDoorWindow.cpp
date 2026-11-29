#ifndef SMARTHOMEBRIDGE_DEVICESONLY

#include "WebVisuDoorWindow.h"

void WebVisuDoorWindow::setPosition(uint8_t position)
{
    _position = position;
    webVisuChanged(_channel);
}

void WebVisuDoorWindow::setMovement(DoorWindowMoveState movement)
{
    _movement = (uint8_t)movement;
    webVisuChanged(_channel);
}

void WebVisuDoorWindow::setObstructionDetected(bool obstructionDetected)
{
    _obstructionDetected = obstructionDetected;
    webVisuChanged(_channel);
}

size_t WebVisuDoorWindow::webVisuEncodeState(uint8_t* buf, size_t maxLen) const
{
    if (maxLen < 3)
        return 0;
    buf[0] = _position;
    buf[1] = _movement;
    buf[2] = _obstructionDetected ? 1 : 0;
    return 3;
}

bool WebVisuDoorWindow::webVisuCommand(uint8_t op, const uint8_t* args, size_t len)
{
    if (_channel == nullptr || op != WebVisuProtocol::OpLevel || len < 1)
        return false;
    _channel->commandPosition(this, clampPercent(args[0]));
    return true;
}

#endif

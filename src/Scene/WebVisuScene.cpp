#ifndef SMARTHOMEBRIDGE_DEVICESONLY

#include "WebVisuScene.h"

void WebVisuScene::setActivating(bool activating)
{
    _activating = activating;
    webVisuChanged(_channel);
}

size_t WebVisuScene::webVisuEncodeState(uint8_t* buf, size_t maxLen) const
{
    if (maxLen < 1)
        return 0;
    buf[0] = _activating ? 1 : 0;
    return 1;
}

bool WebVisuScene::webVisuCommand(uint8_t op, const uint8_t* args, size_t len)
{
    if (_channel == nullptr || op != WebVisuProtocol::OpActivate)
        return false;
    _channel->commandActivate(this);
    return true;
}

#endif

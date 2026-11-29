#ifndef SMARTHOMEBRIDGE_DEVICESONLY

#include "WebVisuWidgetBase.h"

#include "KnxChannelBase.h"
#include "WebVisuBridge.h"

void WebVisuWidgetBase::webVisuChanged(KnxChannelBase* channel)
{
    if (channel != nullptr && _webVisuBridge != nullptr)
        _webVisuBridge->markChanged(channel->channelIndex());
}

#endif

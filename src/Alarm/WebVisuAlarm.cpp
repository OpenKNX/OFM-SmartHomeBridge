#ifndef SMARTHOMEBRIDGE_DEVICESONLY

#include "WebVisuAlarm.h"

void WebVisuAlarm::setDetected(bool detected)
{
    _detected = detected;
    webVisuChanged(_channel);
}

size_t WebVisuAlarm::webVisuEncodeState(uint8_t* buf, size_t maxLen) const
{
    if (maxLen < 1)
        return 0;
    buf[0] = _detected ? 1 : 0;
    return 1;
}

#endif

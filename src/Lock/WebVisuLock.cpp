#ifndef SMARTHOMEBRIDGE_DEVICESONLY

#include "WebVisuLock.h"

void WebVisuLock::setBit(uint8_t bit, bool value)
{
    _bits = value ? (_bits | bit) : (_bits & ~bit);
    webVisuChanged(_channel);
}

void WebVisuLock::setLocked(bool lock) { setBit(1, lock); }
void WebVisuLock::setBlocked(bool lock) { setBit(2, lock); }
void WebVisuLock::setUnlocking(bool unlocking) { setBit(4, unlocking); }
void WebVisuLock::setLocking(bool locking) { setBit(8, locking); }

size_t WebVisuLock::webVisuEncodeState(uint8_t* buf, size_t maxLen) const
{
    if (maxLen < 1)
        return 0;
    buf[0] = _bits;
    return 1;
}

bool WebVisuLock::webVisuCommand(uint8_t op, const uint8_t* args, size_t len)
{
    if (_channel == nullptr || op != WebVisuProtocol::OpLock || len < 1)
        return false;
    _channel->commandLock(this, args[0] != 0);
    return true;
}

#endif

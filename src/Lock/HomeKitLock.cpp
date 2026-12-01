#if !defined(SMARTHOMEBRIDGE_DEVICESONLY) && !defined(OPENBUS_MATTER)

#include "HomeKitLock.h"

HomeKitLock::HomeKitLock(int device) : device(device)
{
}

void HomeKitLock::setup(uint8_t _channelIndex)
{
    new HomeKit::Accessory(device, _channel->getNameInUTF8());
    new ServiceImplementationLock(this);

    lockCurrentState = new HomeKit::Characteristic::LockCurrentState();
    lockCurrentState->setVal(HomeKit::Characteristic::LockCurrentState::UNLOCKED);
    lockTargetState = new HomeKit::Characteristic::LockTargetState();
    lockCurrentState->setVal(HomeKit::Characteristic::LockCurrentState::UNLOCKED);
}

boolean HomeKitLock::update()
{
    if (lockTargetState->updated() && !_ignoreUpdate)
    {
        _channel->commandLock(this, lockTargetState->getNewVal() == HomeKit::Characteristic::LockTargetState::LOCK);
    }
    return (true);
}

void HomeKitLock::setLocked(bool locked)
{
    _locked = locked;
    updateState();
    if (!_targetStateInitialized)
    {
        // Initialize target state to current state on first update
        _targetStateInitialized = true;
    }
}
void HomeKitLock::setBlocked(bool blocked)
{
    _blocked = blocked;
    updateState();
}

void HomeKitLock::setUnlocking(bool unlocking)
{
    _unlocking = unlocking;
    updateState();
}

void HomeKitLock::setLocking(bool locking)
{
    _locking = locking;
    updateState();
}

void HomeKitLock::updateState()
{

    if (_blocked)
    {
        logDebug("Lock", "Lock is blocked");
        lockCurrentState->setVal(HomeKit::Characteristic::LockCurrentState::JAMMED);
    }
    else if (_unlocking)
    {
        logDebug("Lock", "Lock is unlocking");
        updateTargetState(HomeKit::Characteristic::LockTargetState::UNLOCK);
        lockCurrentState->setVal(HomeKit::Characteristic::LockCurrentState::LOCKED);
    }
    else if (_locking)
    {
        logDebug("Lock", "Lock is locking");
        updateTargetState(HomeKit::Characteristic::LockTargetState::LOCK);
        lockCurrentState->setVal(HomeKit::Characteristic::LockCurrentState::UNLOCKED);
       
    }
    else if (_locked)
    {
        logDebug("Lock", "Lock is locked");
        updateTargetState(HomeKit::Characteristic::LockTargetState::LOCK);
        lockCurrentState->setVal(HomeKit::Characteristic::LockCurrentState::LOCKED);
    }
    else
    {
        logDebug("Lock", "Lock is unlocked");
        updateTargetState(HomeKit::Characteristic::LockTargetState::UNLOCK);
        lockCurrentState->setVal(HomeKit::Characteristic::LockCurrentState::UNLOCKED);
    }
}

void HomeKitLock::updateTargetState(HomeKit::Characteristic::LockTargetState::Value_t targetState)
{
     if (lockTargetState->getVal<HomeKit::Characteristic::LockTargetState::Value_t>() != targetState)
     {
        _ignoreUpdate = true;
        lockTargetState->setVal(targetState);
        _ignoreUpdate = false;
     }
}

#endif

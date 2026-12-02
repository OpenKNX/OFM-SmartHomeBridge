#if !defined(SMARTHOMEBRIDGE_DEVICESONLY) && defined(OPENBUS_MATTER)

#include "MatterLock.h"
#include "../MatterConvert.h"
#include <app/clusters/door-lock-server/door-lock-server.h>

using namespace esp_matter;
using namespace chip::app::Clusters;

// all locks of the bridge, for the door lock command callbacks (by endpoint)
static DynamicPointerArray<MatterLock> sLocks;

MatterLock::MatterLock(MatterBridge* bridge, uint8_t channelIndex)
    : MatterBridgedDevice(bridge, channelIndex)
{
}

MatterLock::~MatterLock()
{
    sLocks.remove(this);
    _bridge->unregisterDevice(this);
}

void MatterLock::setup(uint8_t _channelIndex)
{
    sLocks.push_back(this);
    registerAtBridge();
}

const char* MatterLock::matterTypeName()
{
    return "Door Lock";
}

uint32_t MatterLock::matterDeviceTypeId()
{
    return endpoint::door_lock::get_device_type_id();
}

esp_err_t MatterLock::addDeviceType(endpoint_t* ep)
{
    endpoint::door_lock::config_t config;
    config.door_lock.lock_state = MatterConvert::lockState(_locked, _blocked);
    config.door_lock.lock_type = (uint8_t)DoorLock::DlLockType::kDeadBolt;
    config.door_lock.actuator_enabled = true;
    return endpoint::door_lock::add(ep, &config);
}

// KNX -> Matter (OpenBUS loop)
void MatterLock::setLocked(bool locked)
{
    _locked = locked;
    updateState();
}

void MatterLock::setBlocked(bool blocked)
{
    _blocked = blocked;
    updateState();
}

void MatterLock::updateState()
{
    updateAttribute(DoorLock::Id, DoorLock::Attributes::LockState::Id, esp_matter_nullable_enum8(MatterConvert::lockState(_locked, _blocked)));
}

void MatterLock::pushState()
{
    updateState();
}

// CHIP task
bool MatterLock::requestLock(uint16_t endpointId, bool lock)
{
    for (auto it = sLocks.begin(); it != sLocks.end(); ++it)
    {
        MatterLock* device = *it;
        if (device->isExported() && device->getEndPointId() == endpointId)
        {
            device->_request = lock ? 1 : 2;
            device->markPending();
            return true;
        }
    }
    return false;
}

// Matter -> KNX (OpenBUS loop)
bool MatterLock::processPending()
{
    uint8_t request = _request;
    _request = 0;
    if (request != 0)
        _channel->commandLock(this, request == 1);
    return true;
}

// esp-matter: the door lock cluster init callback is part of the application (as in the esp-matter door lock example)
void emberAfDoorLockClusterInitCallback(chip::EndpointId endpointId)
{
    DoorLockServer::Instance().InitServer(endpointId);
}

// CHIP door lock server: application callbacks (weak defaults in door-lock-server-callback.cpp fail the command)
bool emberAfPluginDoorLockOnDoorLockCommand(chip::EndpointId endpointId, const Nullable<chip::FabricIndex>& fabricIdx,
                                            const Nullable<chip::NodeId>& nodeId, const Optional<chip::ByteSpan>& pinCode,
                                            OperationErrorEnum& err)
{
    if (MatterLock::requestLock(endpointId, true))
        return true;
    err = OperationErrorEnum::kUnspecified;
    return false;
}

bool emberAfPluginDoorLockOnDoorUnlockCommand(chip::EndpointId endpointId, const Nullable<chip::FabricIndex>& fabricIdx,
                                              const Nullable<chip::NodeId>& nodeId, const Optional<chip::ByteSpan>& pinCode,
                                              OperationErrorEnum& err)
{
    if (MatterLock::requestLock(endpointId, false))
        return true;
    err = OperationErrorEnum::kUnspecified;
    return false;
}

#endif

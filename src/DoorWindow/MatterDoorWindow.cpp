#if !defined(SMARTHOMEBRIDGE_DEVICESONLY) && defined(OPENBUS_MATTER)

#include "MatterDoorWindow.h"
#include "knxprod.h"

using namespace esp_matter;
using namespace chip::app::Clusters;

MatterDoorWindow::MatterDoorWindow(MatterBridge* bridge, uint8_t channelIndex)
    : MatterBridgedDevice(bridge, channelIndex)
{
}

MatterDoorWindow::~MatterDoorWindow()
{
    _bridge->unregisterDevice(this);
}

void MatterDoorWindow::setup(uint8_t _channelIndex)
{
    _type = ParamBRI_CHDeviceType;
    registerAtBridge();
}

const char* MatterDoorWindow::matterTypeName()
{
    switch (_type)
    {
    case 91: return "Window Covering (Door)";
    case 92: return "Window Covering (Garage Door)";
    default: return "Window Covering (Window)";
    }
}

uint32_t MatterDoorWindow::matterDeviceTypeId()
{
    return endpoint::window_covering::get_device_type_id();
}

esp_err_t MatterDoorWindow::addDeviceType(endpoint_t* ep)
{
    // garage door: roller shutter; window and door: swinging shutter (closest end product types)
    bool garage = _type == 92;
    endpoint::window_covering::config_t config(garage ? (uint8_t)WindowCovering::EndProductType::kRollerShutter
                                                      : (uint8_t)WindowCovering::EndProductType::kSwingingShutter);
    config.window_covering.type = garage ? (uint8_t)WindowCovering::Type::kRollerShadeExterior : (uint8_t)WindowCovering::Type::kShutter;
    config.window_covering.config_status = 0x01; // operational
    config.window_covering.feature_flags = cluster::window_covering::feature::lift::get_id() |
                                           cluster::window_covering::feature::position_aware_lift::get_id();
    _liftTarget = MatterConvert::doorWindowToPercent100ths(_position);
    config.window_covering.features.position_aware_lift.current_position_lift_percent_100ths = _liftTarget;
    config.window_covering.features.position_aware_lift.target_position_lift_percent_100ths = _liftTarget;
    esp_err_t err = endpoint::window_covering::add(ep, &config);
    if (err != ESP_OK)
        return err;
    deferPersistence(ep, WindowCovering::Id, WindowCovering::Attributes::CurrentPositionLiftPercent100ths::Id);
    deferPersistence(ep, WindowCovering::Id, WindowCovering::Attributes::TargetPositionLiftPercent100ths::Id);
    return ESP_OK;
}

// KNX -> Matter (OpenBUS loop)
void MatterDoorWindow::setPosition(uint8_t position)
{
    _position = position > 100 ? 100 : position;
    uint16_t value = MatterConvert::doorWindowToPercent100ths(_position);
    updateAttribute(WindowCovering::Id, WindowCovering::Attributes::CurrentPositionLiftPercent100ths::Id, esp_matter_nullable_uint16(value));
    if (_movement == DoorWindowMoveStateHold)
    {
        _liftTarget = value;
        updateAttribute(WindowCovering::Id, WindowCovering::Attributes::TargetPositionLiftPercent100ths::Id, esp_matter_nullable_uint16(value));
    }
}

void MatterDoorWindow::setMovement(DoorWindowMoveState movement)
{
    _movement = movement;
    updateOperationalStatus();
    if (movement == DoorWindowMoveStateHold)
        setPosition(_position);
}

void MatterDoorWindow::updateOperationalStatus()
{
    uint8_t status = MatterConvert::operationalStatus(_movement == DoorWindowMoveStateOpening, _movement == DoorWindowMoveStateClosing, false);
    updateAttribute(WindowCovering::Id, WindowCovering::Attributes::OperationalStatus::Id, esp_matter_bitmap8(status));
}

void MatterDoorWindow::setObstructionDetected(bool obstructionDetected)
{
    // no attribute in Window Covering (see class comment)
}

void MatterDoorWindow::pushState()
{
    updateOperationalStatus();
    setPosition(_position);
}

// CHIP task
bool MatterDoorWindow::isKnxAttribute(uint32_t clusterId, uint32_t attributeId)
{
    return clusterId == WindowCovering::Id && attributeId == WindowCovering::Attributes::TargetPositionLiftPercent100ths::Id;
}

// Matter -> KNX (OpenBUS loop)
bool MatterDoorWindow::processPending()
{
    esp_matter_attr_val_t target = esp_matter_invalid(nullptr);
    if (!readAttribute(WindowCovering::Id, WindowCovering::Attributes::TargetPositionLiftPercent100ths::Id, target))
        return false;
    if (chip::app::NumericAttributeTraits<uint16_t>::IsNullValue(target.val.u16) || target.val.u16 == _liftTarget)
        return true;
    _liftTarget = target.val.u16;
    uint8_t percent = MatterConvert::percent100thsToDoorWindow(target.val.u16);
    // StopMotion (target = current) while moving: the current position stops the drive
    _channel->commandPosition(this, _movement != DoorWindowMoveStateHold && percent == _position ? _position : percent);
    return true;
}

#endif

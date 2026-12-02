#if !defined(SMARTHOMEBRIDGE_DEVICESONLY) && defined(OPENBUS_MATTER)

#include "MatterRolladen.h"
#include "knxprod.h"

using namespace esp_matter;
using namespace chip::app::Clusters;

MatterRolladen::MatterRolladen(MatterBridge* bridge, uint8_t channelIndex)
    : MatterBridgedDevice(bridge, channelIndex)
{
}

MatterRolladen::~MatterRolladen()
{
    _bridge->unregisterDevice(this);
}

void MatterRolladen::setup(uint8_t _channelIndex)
{
    registerAtBridge();
}

const char* MatterRolladen::matterTypeName()
{
    return coveringType() == (uint8_t)WindowCovering::Type::kAwning ? "Window Covering (Awning)" : "Window Covering";
}

uint32_t MatterRolladen::matterDeviceTypeId()
{
    return endpoint::window_covering::get_device_type_id();
}

uint8_t MatterRolladen::coveringType()
{
    uint8_t _channelIndex = channelIndex(); // used by the Param macro
    return ParamBRI_CHDeviceType == 32 ? (uint8_t)WindowCovering::Type::kAwning : (uint8_t)WindowCovering::Type::kRollerShadeExterior;
}

uint8_t MatterRolladen::endProductType()
{
    return coveringType() == (uint8_t)WindowCovering::Type::kAwning ? (uint8_t)WindowCovering::EndProductType::kAwningTerracePatio
                                                                   : (uint8_t)WindowCovering::EndProductType::kRollerShutter;
}

esp_err_t MatterRolladen::addDeviceType(endpoint_t* ep)
{
    endpoint::window_covering::config_t config(endProductType());
    config.window_covering.type = coveringType();
    config.window_covering.config_status = 0x01; // operational (position aware bits are added by the features)
    config.window_covering.feature_flags = cluster::window_covering::feature::lift::get_id() |
                                           cluster::window_covering::feature::position_aware_lift::get_id();
    _liftTarget = MatterConvert::blindsToPercent100ths(_position);
    config.window_covering.features.position_aware_lift.current_position_lift_percent_100ths = _liftTarget;
    config.window_covering.features.position_aware_lift.target_position_lift_percent_100ths = _liftTarget;
    if (hasTilt())
    {
        config.window_covering.feature_flags |= cluster::window_covering::feature::tilt::get_id() |
                                                cluster::window_covering::feature::position_aware_tilt::get_id();
        config.window_covering.features.position_aware_tilt.current_position_tilt_percent_100ths = (uint16_t)0;
        config.window_covering.features.position_aware_tilt.target_position_tilt_percent_100ths = (uint16_t)0;
    }
    esp_err_t err = endpoint::window_covering::add(ep, &config);
    if (err != ESP_OK)
        return err;
    // KNX status changes often while moving: no flash write per change
    deferPersistence(ep, WindowCovering::Id, WindowCovering::Attributes::CurrentPositionLiftPercent100ths::Id);
    deferPersistence(ep, WindowCovering::Id, WindowCovering::Attributes::TargetPositionLiftPercent100ths::Id);
    if (hasTilt())
    {
        deferPersistence(ep, WindowCovering::Id, WindowCovering::Attributes::CurrentPositionTiltPercent100ths::Id);
        deferPersistence(ep, WindowCovering::Id, WindowCovering::Attributes::TargetPositionTiltPercent100ths::Id);
    }
    return ESP_OK;
}

// KNX -> Matter (OpenBUS loop)
void MatterRolladen::setPosition(uint8_t position)
{
    _position = position > 100 ? 100 : position;
    uint16_t value = MatterConvert::blindsToPercent100ths(_position);
    updateAttribute(WindowCovering::Id, WindowCovering::Attributes::CurrentPositionLiftPercent100ths::Id, esp_matter_nullable_uint16(value));
    if (_movement == MoveStateHold)
    {
        // standing still: target = current (the controller shows no movement)
        _liftTarget = value;
        updateAttribute(WindowCovering::Id, WindowCovering::Attributes::TargetPositionLiftPercent100ths::Id, esp_matter_nullable_uint16(value));
    }
}

void MatterRolladen::setMovement(MoveState movement)
{
    _movement = movement;
    updateOperationalStatus();
    if (movement == MoveStateHold)
        setPosition(_position);
}

void MatterRolladen::updateOperationalStatus()
{
    uint8_t status = MatterConvert::operationalStatus(_movement == MoveStateUp, _movement == MoveStateDown, hasTilt());
    updateAttribute(WindowCovering::Id, WindowCovering::Attributes::OperationalStatus::Id, esp_matter_bitmap8(status));
}

void MatterRolladen::pushState()
{
    updateOperationalStatus();
    setPosition(_position);
}

// CHIP task
bool MatterRolladen::isKnxAttribute(uint32_t clusterId, uint32_t attributeId)
{
    return clusterId == WindowCovering::Id &&
           (attributeId == WindowCovering::Attributes::TargetPositionLiftPercent100ths::Id ||
            (hasTilt() && attributeId == WindowCovering::Attributes::TargetPositionTiltPercent100ths::Id));
}

// Matter -> KNX (OpenBUS loop)
bool MatterRolladen::processPending()
{
    esp_matter_attr_val_t target = esp_matter_invalid(nullptr);
    if (!readAttribute(WindowCovering::Id, WindowCovering::Attributes::TargetPositionLiftPercent100ths::Id, target))
        return false;
    if (chip::app::NumericAttributeTraits<uint16_t>::IsNullValue(target.val.u16) || target.val.u16 == _liftTarget)
        return true;
    _liftTarget = target.val.u16;
    uint8_t percent = MatterConvert::percent100thsToBlinds(target.val.u16);
    if (_movement != MoveStateHold && percent == _position)
    {
        // StopMotion (target = current position) while moving: the current position stops the actuator,
        // at 0 / 100 % the channel sends the stop telegram (if configured)
        _channel->commandPosition(this, _position);
        return true;
    }
    _channel->commandPosition(this, percent);
    return true;
}

#endif

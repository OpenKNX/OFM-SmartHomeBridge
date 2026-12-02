#if !defined(SMARTHOMEBRIDGE_DEVICESONLY) && defined(OPENBUS_MATTER)

#include "MatterJalousie.h"

using namespace esp_matter;
using namespace chip::app::Clusters;

MatterJalousie::MatterJalousie(MatterBridge* bridge, uint8_t channelIndex)
    : MatterRolladen(bridge, channelIndex)
{
}

const char* MatterJalousie::matterTypeName()
{
    return "Window Covering (Tilt)";
}

uint8_t MatterJalousie::coveringType()
{
    return (uint8_t)WindowCovering::Type::kTiltBlindLiftAndTilt;
}

uint8_t MatterJalousie::endProductType()
{
    return (uint8_t)WindowCovering::EndProductType::kExteriorVenetianBlind;
}

// KNX -> Matter (OpenBUS loop)
void MatterJalousie::setSlatPosition(uint8_t slatPosition)
{
    _slatPosition = slatPosition > 100 ? 100 : slatPosition;
    uint16_t value = MatterConvert::blindsToPercent100ths(_slatPosition);
    updateAttribute(WindowCovering::Id, WindowCovering::Attributes::CurrentPositionTiltPercent100ths::Id, esp_matter_nullable_uint16(value));
    if (_movement == MoveStateHold)
    {
        _tiltTarget = value;
        updateAttribute(WindowCovering::Id, WindowCovering::Attributes::TargetPositionTiltPercent100ths::Id, esp_matter_nullable_uint16(value));
    }
}

void MatterJalousie::setMovement(MoveState movement)
{
    MatterRolladen::setMovement(movement);
    if (movement == MoveStateHold)
        setSlatPosition(_slatPosition);
}

void MatterJalousie::pushState()
{
    MatterRolladen::pushState();
    setSlatPosition(_slatPosition);
}

// Matter -> KNX (OpenBUS loop): lift as for the roller shutter, then the tilt
bool MatterJalousie::processPending()
{
    if (!MatterRolladen::processPending())
        return false;
    esp_matter_attr_val_t target = esp_matter_invalid(nullptr);
    if (!readAttribute(WindowCovering::Id, WindowCovering::Attributes::TargetPositionTiltPercent100ths::Id, target))
        return true; // lift is done, the tilt is not repeated (CHIP stack busy: rare)
    if (chip::app::NumericAttributeTraits<uint16_t>::IsNullValue(target.val.u16) || target.val.u16 == _tiltTarget)
        return true;
    _tiltTarget = target.val.u16;
    _channel->commandSlatPosition(this, MatterConvert::percent100thsToBlinds(target.val.u16));
    return true;
}

#endif

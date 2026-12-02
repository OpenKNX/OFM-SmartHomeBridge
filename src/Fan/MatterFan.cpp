#if !defined(SMARTHOMEBRIDGE_DEVICESONLY) && defined(OPENBUS_MATTER)

#include "MatterFan.h"
#include "knxprod.h"

using namespace esp_matter;
using namespace chip::app::Clusters;

static constexpr uint8_t FanModeOff = (uint8_t)FanControl::FanModeEnum::kOff;
static constexpr uint8_t FanModeHigh = (uint8_t)FanControl::FanModeEnum::kHigh;
static constexpr uint8_t FanModeAuto = (uint8_t)FanControl::FanModeEnum::kAuto;

MatterFanDevice::MatterFanDevice(MatterBridge* bridge, uint8_t channelIndex)
    : MatterBridgedDevice(bridge, channelIndex)
{
}

MatterFanDevice::~MatterFanDevice()
{
    _bridge->unregisterDevice(this);
}

void MatterFanDevice::setup(uint8_t _channelIndex)
{
    _autoSupported = ParamBRI_CHFanAutomatic != 0;
    registerAtBridge();
}

const char* MatterFanDevice::matterTypeName()
{
    return "Fan";
}

uint32_t MatterFanDevice::matterDeviceTypeId()
{
    return endpoint::fan::get_device_type_id();
}

esp_err_t MatterFanDevice::addDeviceType(endpoint_t* ep)
{
    endpoint::fan::config_t config;
    config.fan_control.fan_mode_sequence = _autoSupported ? (uint8_t)FanControl::FanModeSequenceEnum::kOffHighAuto
                                                          : (uint8_t)FanControl::FanModeSequenceEnum::kOffHigh;
    config.fan_control.fan_mode = FanModeOff;
    config.fan_control.percent_setting = (uint8_t)0;
    config.fan_control.percent_current = 0;
    esp_err_t err = endpoint::fan::add(ep, &config);
    if (err != ESP_OK)
        return err;
    // the sequence with Auto requires the Auto feature (AUT)
    if (_autoSupported)
    {
        err = cluster::fan_control::feature::fan_auto::add(cluster::get(ep, FanControl::Id));
        if (err != ESP_OK)
            return err;
    }
    deferPersistence(ep, FanControl::Id, FanControl::Attributes::FanMode::Id);
    deferPersistence(ep, FanControl::Id, FanControl::Attributes::PercentSetting::Id);
    return ESP_OK;
}

// KNX -> Matter (OpenBUS loop)
void MatterFanDevice::setPower(bool on)
{
    _power = on;
    updateState();
}

void MatterFanDevice::setAutomatic(bool automatic)
{
    _automatic = automatic && _autoSupported;
    updateState();
}

void MatterFanDevice::updateState()
{
    _knownMode = _automatic ? FanModeAuto : (_power ? FanModeHigh : FanModeOff);
    _knownPercent = _power ? 100 : 0;
    updateAttribute(FanControl::Id, FanControl::Attributes::FanMode::Id, esp_matter_enum8(_knownMode));
    updateAttribute(FanControl::Id, FanControl::Attributes::PercentSetting::Id, esp_matter_nullable_uint8(_knownPercent));
    updateAttribute(FanControl::Id, FanControl::Attributes::PercentCurrent::Id, esp_matter_uint8(_knownPercent));
}

void MatterFanDevice::pushState()
{
    updateState();
}

// CHIP task
bool MatterFanDevice::isKnxAttribute(uint32_t clusterId, uint32_t attributeId)
{
    return clusterId == FanControl::Id &&
           (attributeId == FanControl::Attributes::FanMode::Id || attributeId == FanControl::Attributes::PercentSetting::Id);
}

// Matter -> KNX (OpenBUS loop)
bool MatterFanDevice::processPending()
{
    esp_matter_attr_val_t mode = esp_matter_invalid(nullptr), percent = esp_matter_invalid(nullptr);
    if (!readAttribute(FanControl::Id, FanControl::Attributes::FanMode::Id, mode) ||
        !readAttribute(FanControl::Id, FanControl::Attributes::PercentSetting::Id, percent))
        return false;
    bool modeChanged = mode.val.u8 != _knownMode;
    bool percentChanged = percent.val.u8 != _knownPercent;
    _knownMode = mode.val.u8;
    _knownPercent = percent.val.u8;
    bool power = _power;
    bool automatic = _automatic;
    if (modeChanged)
    {
        if (mode.val.u8 == FanModeOff)
        {
            power = false;
            automatic = false;
        }
        else if (mode.val.u8 == FanModeAuto && _autoSupported)
            automatic = true;
        else
        {
            power = true;
            automatic = false;
        }
    }
    else if (percentChanged && !chip::app::NumericAttributeTraits<uint8_t>::IsNullValue(percent.val.u8))
        power = percent.val.u8 > 0;

    if (automatic != _automatic)
    {
        _automatic = automatic;
        _channel->commandAutomatic(this, automatic);
    }
    if (power != _power)
    {
        _power = power;
        _channel->commandPower(this, power);
    }
    // the CHIP fan server accepts Auto also without automatic in the ETS: the fan is switched on, the mode shows High
    if (modeChanged && mode.val.u8 == FanModeAuto && !_autoSupported)
        updateState();
    return true;
}

#endif

#if !defined(SMARTHOMEBRIDGE_DEVICESONLY) && defined(OPENBUS_MATTER)

#include "MatterDimmer.h"
#include <app/util/attribute-storage-null-handling.h>

using namespace esp_matter;
using namespace chip::app::Clusters;

MatterDimmer::MatterDimmer(MatterBridge* bridge, uint8_t channelIndex)
    : MatterBridgedDevice(bridge, channelIndex)
{
}

MatterDimmer::~MatterDimmer()
{
    _bridge->unregisterDevice(this);
}

void MatterDimmer::setup(uint8_t _channelIndex)
{
    registerAtBridge();
}

const char* MatterDimmer::matterTypeName()
{
    return "Dimmable Light";
}

uint32_t MatterDimmer::matterDeviceTypeId()
{
    return endpoint::dimmable_light::get_device_type_id();
}

esp_err_t MatterDimmer::addDeviceType(endpoint_t* ep)
{
    endpoint::dimmable_light::config_t config;
    config.on_off.on_off = _brightness > 0;
    config.on_off_lighting.start_up_on_off = nullptr; // KNX decides the state after a restart
    config.level_control.current_level = _lastLevel;
    config.level_control_lighting.start_up_current_level = nullptr;
    esp_err_t err = endpoint::dimmable_light::add(ep, &config);
    if (err != ESP_OK)
        return err;
    // KNX status and dimming change these often: no flash write per change
    deferPersistence(ep, OnOff::Id, OnOff::Attributes::OnOff::Id);
    deferPersistence(ep, LevelControl::Id, LevelControl::Attributes::CurrentLevel::Id);
    return ESP_OK;
}

// KNX -> Matter (OpenBUS loop), brightness in %
void MatterDimmer::setBrightness(uint8_t brightness)
{
    if (brightness > 100)
        brightness = 100;
    _brightness = brightness;
    if (brightness > 0)
    {
        // keep the level when it already shows this brightness (level -> % -> level is not lossless, the
        // controller would see the slider jump by one step)
        if (MatterConvert::levelToPercent(_lastLevel) != brightness)
            _lastLevel = MatterConvert::percentToLevel(brightness);
        updateAttribute(LevelControl::Id, LevelControl::Attributes::CurrentLevel::Id, esp_matter_nullable_uint8(_lastLevel));
        updateAttribute(OnOff::Id, OnOff::Attributes::OnOff::Id, esp_matter_bool(true));
    }
    else
    {
        updateAttribute(OnOff::Id, OnOff::Attributes::OnOff::Id, esp_matter_bool(false));
    }
}

void MatterDimmer::pushState()
{
    setBrightness(_brightness);
}

// CHIP task
bool MatterDimmer::isKnxAttribute(uint32_t clusterId, uint32_t attributeId)
{
    return (clusterId == OnOff::Id && attributeId == OnOff::Attributes::OnOff::Id) ||
           (clusterId == LevelControl::Id && attributeId == LevelControl::Attributes::CurrentLevel::Id);
}

// Matter -> KNX (OpenBUS loop): one KNX command for the settled state
bool MatterDimmer::processPending()
{
    esp_matter_attr_val_t onOff = esp_matter_invalid(nullptr);
    esp_matter_attr_val_t currentLevel = esp_matter_invalid(nullptr);
    if (!readAttribute(OnOff::Id, OnOff::Attributes::OnOff::Id, onOff) ||
        !readAttribute(LevelControl::Id, LevelControl::Attributes::CurrentLevel::Id, currentLevel))
        return false;
    uint8_t level = _lastLevel;
    if (!chip::app::NumericAttributeTraits<uint8_t>::IsNullValue(currentLevel.val.u8))
        level = currentLevel.val.u8 < MatterConvert::LevelMin ? MatterConvert::LevelMin : currentLevel.val.u8;

    MatterConvert::DimmerDecision decision = MatterConvert::dimmerDecision(onOff.val.b, level, _lastLevel, _brightness);
    _lastLevel = level;
    switch (decision.action)
    {
    case MatterConvert::DimmerAction::Off:
        // the level stays for the next switch on
        _brightness = 0;
        _channel->commandPower(this, false);
        break;
    case MatterConvert::DimmerAction::Brightness:
        _brightness = decision.brightness;
        _channel->commandBrightness(this, _brightness);
        break;
    case MatterConvert::DimmerAction::On:
        // switch-on behaviour of the ETS configuration (last / fixed brightness), the channel reports the
        // brightness back with setBrightness()
        _channel->commandPower(this, true);
        break;
    case MatterConvert::DimmerAction::None:
        break;
    }
    return true;
}

#endif

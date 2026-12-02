#if !defined(SMARTHOMEBRIDGE_DEVICESONLY) && defined(OPENBUS_MATTER)

#include "MatterRGB.h"

using namespace esp_matter;
using namespace chip::app::Clusters;

MatterRGB::MatterRGB(MatterBridge* bridge, uint8_t channelIndex)
    : MatterBridgedDevice(bridge, channelIndex)
{
}

MatterRGB::~MatterRGB()
{
    _bridge->unregisterDevice(this);
}

void MatterRGB::setup(uint8_t _channelIndex)
{
    registerAtBridge();
}

const char* MatterRGB::matterTypeName()
{
    return "Extended Color Light";
}

uint32_t MatterRGB::matterDeviceTypeId()
{
    return endpoint::extended_color_light::get_device_type_id();
}

esp_err_t MatterRGB::addDeviceType(endpoint_t* ep)
{
    MatterConvert::Hsv hsv = MatterConvert::rgbToHsv(MatterConvert::knxToRgb(_rgb));
    endpoint::extended_color_light::config_t config;
    config.on_off.on_off = _power;
    config.on_off_lighting.start_up_on_off = nullptr; // KNX decides the state after a restart
    config.level_control.current_level = hsv.level;
    config.level_control_lighting.start_up_current_level = nullptr;
    config.color_control.color_mode = (uint8_t)ColorControl::ColorMode::kCurrentHueAndCurrentSaturation;
    config.color_control.enhanced_color_mode = (uint8_t)ColorControl::ColorMode::kCurrentHueAndCurrentSaturation;
    config.color_control_color_temperature.start_up_color_temperature_mireds = nullptr;
    esp_err_t err = endpoint::extended_color_light::add(ep, &config);
    if (err != ESP_OK)
        return err;
    // hue / saturation is optional for the device type, KNX RGB maps best to it
    cluster_t* color = cluster::get(ep, ColorControl::Id);
    cluster::color_control::feature::hue_saturation::config_t hs;
    hs.current_hue = hsv.hue;
    hs.current_saturation = hsv.saturation;
    err = cluster::color_control::feature::hue_saturation::add(color, &hs);
    if (err != ESP_OK)
        return err;
    // KNX status and color changes: no flash write per change
    deferPersistence(ep, OnOff::Id, OnOff::Attributes::OnOff::Id);
    deferPersistence(ep, LevelControl::Id, LevelControl::Attributes::CurrentLevel::Id);
    deferPersistence(ep, ColorControl::Id, ColorControl::Attributes::CurrentHue::Id);
    deferPersistence(ep, ColorControl::Id, ColorControl::Attributes::CurrentSaturation::Id);
    deferPersistence(ep, ColorControl::Id, ColorControl::Attributes::CurrentX::Id);
    deferPersistence(ep, ColorControl::Id, ColorControl::Attributes::CurrentY::Id);
    deferPersistence(ep, ColorControl::Id, ColorControl::Attributes::ColorTemperatureMireds::Id);
    return ESP_OK;
}

// KNX -> Matter (OpenBUS loop)
void MatterRGB::setPower(bool on)
{
    _power = on;
    updateAttribute(OnOff::Id, OnOff::Attributes::OnOff::Id, esp_matter_bool(on));
}

void MatterRGB::setRGB(uint32_t rgb)
{
    // 0 is "off" in KNX RGB: only the power state (setPower), the color stays for the next switch on
    if (rgb == 0)
        return;
    _rgb = rgb;
    MatterConvert::Rgb color = MatterConvert::knxToRgb(rgb);
    MatterConvert::Hsv hsv = MatterConvert::rgbToHsv(color);
    uint16_t x, y;
    MatterConvert::rgbToXy(color, x, y);
    const uint8_t hsMode = (uint8_t)ColorControl::ColorMode::kCurrentHueAndCurrentSaturation;
    updateAttribute(ColorControl::Id, ColorControl::Attributes::CurrentHue::Id, esp_matter_uint8(hsv.hue));
    updateAttribute(ColorControl::Id, ColorControl::Attributes::CurrentSaturation::Id, esp_matter_uint8(hsv.saturation));
    updateAttribute(ColorControl::Id, ColorControl::Attributes::CurrentX::Id, esp_matter_uint16(x));
    updateAttribute(ColorControl::Id, ColorControl::Attributes::CurrentY::Id, esp_matter_uint16(y));
    updateAttribute(ColorControl::Id, ColorControl::Attributes::ColorMode::Id, esp_matter_enum8(hsMode));
    updateAttribute(ColorControl::Id, ColorControl::Attributes::EnhancedColorMode::Id, esp_matter_enum8(hsMode));
    updateAttribute(LevelControl::Id, LevelControl::Attributes::CurrentLevel::Id, esp_matter_nullable_uint8(hsv.level));
}

void MatterRGB::pushState()
{
    setRGB(_rgb);
    setPower(_power);
}

// CHIP task
bool MatterRGB::isKnxAttribute(uint32_t clusterId, uint32_t attributeId)
{
    if (clusterId == OnOff::Id)
        return attributeId == OnOff::Attributes::OnOff::Id;
    if (clusterId == LevelControl::Id)
        return attributeId == LevelControl::Attributes::CurrentLevel::Id;
    if (clusterId == ColorControl::Id)
        return attributeId == ColorControl::Attributes::CurrentHue::Id ||
               attributeId == ColorControl::Attributes::CurrentSaturation::Id ||
               attributeId == ColorControl::Attributes::CurrentX::Id ||
               attributeId == ColorControl::Attributes::CurrentY::Id ||
               attributeId == ColorControl::Attributes::ColorTemperatureMireds::Id;
    return false;
}

// Matter -> KNX (OpenBUS loop), settled state
bool MatterRGB::processPending()
{
    esp_matter_attr_val_t onOff = esp_matter_invalid(nullptr), level = esp_matter_invalid(nullptr),
                          mode = esp_matter_invalid(nullptr), hue = esp_matter_invalid(nullptr),
                          sat = esp_matter_invalid(nullptr), x = esp_matter_invalid(nullptr),
                          y = esp_matter_invalid(nullptr), mireds = esp_matter_invalid(nullptr);
    if (!readAttribute(OnOff::Id, OnOff::Attributes::OnOff::Id, onOff) ||
        !readAttribute(LevelControl::Id, LevelControl::Attributes::CurrentLevel::Id, level) ||
        !readAttribute(ColorControl::Id, ColorControl::Attributes::ColorMode::Id, mode) ||
        !readAttribute(ColorControl::Id, ColorControl::Attributes::CurrentHue::Id, hue) ||
        !readAttribute(ColorControl::Id, ColorControl::Attributes::CurrentSaturation::Id, sat) ||
        !readAttribute(ColorControl::Id, ColorControl::Attributes::CurrentX::Id, x) ||
        !readAttribute(ColorControl::Id, ColorControl::Attributes::CurrentY::Id, y) ||
        !readAttribute(ColorControl::Id, ColorControl::Attributes::ColorTemperatureMireds::Id, mireds))
        return false;
    if (!onOff.val.b)
    {
        if (_power)
        {
            _power = false;
            _channel->commandPower(this, false);
        }
        return true;
    }
    uint8_t currentLevel = chip::app::NumericAttributeTraits<uint8_t>::IsNullValue(level.val.u8) ? MatterConvert::LevelMax : level.val.u8;
    if (currentLevel < MatterConvert::LevelMin)
        currentLevel = MatterConvert::LevelMin;
    MatterConvert::Rgb color = MatterConvert::matterColorToRgb(mode.val.u8, hue.val.u8, sat.val.u8, x.val.u16, y.val.u16, mireds.val.u16);
    uint32_t rgb = MatterConvert::rgbToKnx(MatterConvert::scaleRgb(color, currentLevel));
    if (rgb == 0)
        rgb = 0x010101; // lowest level of a dark color: still on
    // the KNX value of the last status gives the same Matter state again: nothing changed except OnOff
    MatterConvert::Hsv knxHsv = MatterConvert::rgbToHsv(MatterConvert::knxToRgb(_rgb));
    bool colorUnchanged = mode.val.u8 == (uint8_t)ColorControl::ColorMode::kCurrentHueAndCurrentSaturation &&
                          hue.val.u8 == knxHsv.hue && sat.val.u8 == knxHsv.saturation && currentLevel == knxHsv.level;
    if (colorUnchanged)
    {
        if (!_power)
        {
            _power = true;
            _channel->commandPower(this, true); // switch on with the last color
        }
        return true;
    }
    _power = true;
    _rgb = rgb;
    _channel->commandRGB(this, rgb);
    return true;
}

#endif

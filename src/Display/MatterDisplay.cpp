#if !defined(SMARTHOMEBRIDGE_DEVICESONLY) && defined(OPENBUS_MATTER)

#include "MatterDisplay.h"

using namespace esp_matter;
using namespace chip::app::Clusters;

bool MatterDisplay::isSupported(DisplayType type)
{
    return type == DisplayTypeTemperature || type == DisplayTypeHumidity || type == DisplayTypeLux;
}

MatterDisplay::MatterDisplay(MatterBridge* bridge, uint8_t channelIndex, DisplayType type)
    : MatterBridgedDevice(bridge, channelIndex), _type(type)
{
}

MatterDisplay::~MatterDisplay()
{
    _bridge->unregisterDevice(this);
}

void MatterDisplay::setup(uint8_t _channelIndex)
{
    registerAtBridge();
}

const char* MatterDisplay::matterTypeName()
{
    switch (_type)
    {
    case DisplayTypeHumidity: return "Humidity Sensor";
    case DisplayTypeLux: return "Light Sensor";
    default: return "Temperature Sensor";
    }
}

uint32_t MatterDisplay::matterDeviceTypeId()
{
    switch (_type)
    {
    case DisplayTypeHumidity: return endpoint::humidity_sensor::get_device_type_id();
    case DisplayTypeLux: return endpoint::light_sensor::get_device_type_id();
    default: return endpoint::temperature_sensor::get_device_type_id();
    }
}

esp_err_t MatterDisplay::addDeviceType(endpoint_t* ep)
{
    // the measured value is set by pushState() after the endpoint is enabled
    esp_err_t err;
    switch (_type)
    {
    case DisplayTypeHumidity:
    {
        endpoint::humidity_sensor::config_t config;
        config.relative_humidity_measurement.min_measured_value = (uint16_t)0;
        config.relative_humidity_measurement.max_measured_value = (uint16_t)10000;
        err = endpoint::humidity_sensor::add(ep, &config);
        break;
    }
    case DisplayTypeLux:
    {
        endpoint::light_sensor::config_t config;
        config.illuminance_measurement.measured_value = nullable<uint16_t>();
        config.illuminance_measurement.min_measured_value = (uint16_t)1;
        config.illuminance_measurement.max_measured_value = (uint16_t)0xFFFE;
        err = endpoint::light_sensor::add(ep, &config);
        break;
    }
    default:
    {
        endpoint::temperature_sensor::config_t config; // min / max stay null (unknown): KNX allows any DPT 9 value
        err = endpoint::temperature_sensor::add(ep, &config);
        break;
    }
    }
    return err;
}

// KNX -> Matter (OpenBUS loop)
void MatterDisplay::setValue(double value)
{
    _value = value;
    switch (_type)
    {
    case DisplayTypeHumidity:
    {
        uint16_t v;
        esp_matter_attr_val_t val = MatterConvert::humidityToMatter(value, v) ? esp_matter_nullable_uint16(v) : esp_matter_nullable_uint16(nullable<uint16_t>());
        updateAttribute(RelativeHumidityMeasurement::Id, RelativeHumidityMeasurement::Attributes::MeasuredValue::Id, val);
        break;
    }
    case DisplayTypeLux:
    {
        uint16_t v;
        esp_matter_attr_val_t val = MatterConvert::luxToMatter(value, v) ? esp_matter_nullable_uint16(v) : esp_matter_nullable_uint16(nullable<uint16_t>());
        updateAttribute(IlluminanceMeasurement::Id, IlluminanceMeasurement::Attributes::MeasuredValue::Id, val);
        break;
    }
    default:
    {
        int16_t v;
        esp_matter_attr_val_t val = MatterConvert::celsiusToMatter(value, v) ? esp_matter_nullable_int16(v) : esp_matter_nullable_int16(nullable<int16_t>());
        updateAttribute(TemperatureMeasurement::Id, TemperatureMeasurement::Attributes::MeasuredValue::Id, val);
        break;
    }
    }
}

void MatterDisplay::pushState()
{
    setValue(_value);
}

#endif

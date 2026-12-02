#if !defined(SMARTHOMEBRIDGE_DEVICESONLY) && defined(OPENBUS_MATTER)

#include "MatterThermostat.h"
#include "knxprod.h"

using namespace esp_matter;
using namespace chip::app::Clusters;

MatterThermostatDevice::MatterThermostatDevice(MatterBridge* bridge, uint8_t channelIndex)
    : MatterBridgedDevice(bridge, channelIndex)
{
}

MatterThermostatDevice::~MatterThermostatDevice()
{
    _bridge->unregisterDevice(this);
}

void MatterThermostatDevice::setup(uint8_t _channelIndex)
{
    _heating = (ParamBRI_CHThermostatMode & 1) != 0;
    _cooling = (ParamBRI_CHThermostatMode & 2) != 0;
    if (!_heating && !_cooling)
        _heating = true; // Matter needs one of both
    _target = KnxChannelThermostat::DEFAULT_TEMPERATURE;
    _heatSetpoint = _coolSetpoint = toSetpoint(_target);
    registerAtBridge();
}

const char* MatterThermostatDevice::matterTypeName()
{
    return "Thermostat";
}

uint32_t MatterThermostatDevice::matterDeviceTypeId()
{
    return endpoint::thermostat::get_device_type_id();
}

int16_t MatterThermostatDevice::toSetpoint(double celsius)
{
    int16_t value = 2000;
    if (!MatterConvert::celsiusToMatter(celsius, value))
        value = 2000;
    return value < SetpointMin ? SetpointMin : (value > SetpointMax ? SetpointMax : value);
}

static void setLimit(cluster_t* cluster, uint32_t attributeId, int16_t value, attribute_t* (*create)(cluster_t*, int16_t))
{
    attribute_t* attr = attribute::get(cluster, attributeId);
    if (attr == nullptr)
        create(cluster, value);
    else
    {
        esp_matter_attr_val_t val = esp_matter_int16(value);
        attribute::set_val(attr, &val);
    }
}

esp_err_t MatterThermostatDevice::addDeviceType(endpoint_t* ep)
{
    endpoint::thermostat::config_t config;
    config.thermostat.local_temperature = nullable<int16_t>();
    config.thermostat.control_sequence_of_operation = MatterConvert::controlSequence(_heating, _cooling);
    _systemMode = MatterConvert::knxModeToSystemMode(_mode);
    config.thermostat.system_mode = _systemMode;
    config.thermostat.feature_flags = 0;
    if (_heating)
        config.thermostat.feature_flags |= cluster::thermostat::feature::heating::get_id();
    if (_cooling)
        config.thermostat.feature_flags |= cluster::thermostat::feature::cooling::get_id();
    if (_heating && _cooling)
        config.thermostat.feature_flags |= cluster::thermostat::feature::auto_mode::get_id();
    config.thermostat.features.heating.occupied_heating_setpoint = _heatSetpoint;
    config.thermostat.features.cooling.occupied_cooling_setpoint = _coolSetpoint;
    config.thermostat.features.auto_mode.min_setpoint_dead_band = 0; // one KNX target: heating = cooling setpoint
    esp_err_t err = endpoint::thermostat::add(ep, &config);
    if (err != ESP_OK)
        return err;
    cluster_t* cluster = cluster::get(ep, Thermostat::Id);
    // optional attribute, not created by the device type: heating / cooling active from KNX
    if (attribute::get(cluster, Thermostat::Attributes::ThermostatRunningState::Id) == nullptr)
        cluster::thermostat::attribute::create_thermostat_running_state(cluster, MatterConvert::runningState(_state));
    if (_heating)
    {
        setLimit(cluster, Thermostat::Attributes::AbsMinHeatSetpointLimit::Id, SetpointMin, cluster::thermostat::attribute::create_abs_min_heat_setpoint_limit);
        setLimit(cluster, Thermostat::Attributes::AbsMaxHeatSetpointLimit::Id, SetpointMax, cluster::thermostat::attribute::create_abs_max_heat_setpoint_limit);
        setLimit(cluster, Thermostat::Attributes::MinHeatSetpointLimit::Id, SetpointMin, cluster::thermostat::attribute::create_min_heat_setpoint_limit);
        setLimit(cluster, Thermostat::Attributes::MaxHeatSetpointLimit::Id, SetpointMax, cluster::thermostat::attribute::create_max_heat_setpoint_limit);
        attribute_t* setpoint = attribute::get(cluster, Thermostat::Attributes::OccupiedHeatingSetpoint::Id);
        if (setpoint != nullptr)
            attribute::add_bounds(setpoint, esp_matter_int16(SetpointMin), esp_matter_int16(SetpointMax));
        deferPersistence(ep, Thermostat::Id, Thermostat::Attributes::OccupiedHeatingSetpoint::Id);
    }
    if (_cooling)
    {
        setLimit(cluster, Thermostat::Attributes::AbsMinCoolSetpointLimit::Id, SetpointMin, cluster::thermostat::attribute::create_abs_min_cool_setpoint_limit);
        setLimit(cluster, Thermostat::Attributes::AbsMaxCoolSetpointLimit::Id, SetpointMax, cluster::thermostat::attribute::create_abs_max_cool_setpoint_limit);
        setLimit(cluster, Thermostat::Attributes::MinCoolSetpointLimit::Id, SetpointMin, cluster::thermostat::attribute::create_min_cool_setpoint_limit);
        setLimit(cluster, Thermostat::Attributes::MaxCoolSetpointLimit::Id, SetpointMax, cluster::thermostat::attribute::create_max_cool_setpoint_limit);
        attribute_t* setpoint = attribute::get(cluster, Thermostat::Attributes::OccupiedCoolingSetpoint::Id);
        if (setpoint != nullptr)
            attribute::add_bounds(setpoint, esp_matter_int16(SetpointMin), esp_matter_int16(SetpointMax));
        deferPersistence(ep, Thermostat::Id, Thermostat::Attributes::OccupiedCoolingSetpoint::Id);
    }
    // KNX status: no flash write per telegram
    deferPersistence(ep, Thermostat::Id, Thermostat::Attributes::LocalTemperature::Id);
    deferPersistence(ep, Thermostat::Id, Thermostat::Attributes::SystemMode::Id);
    return ESP_OK;
}

// KNX -> Matter (OpenBUS loop)
void MatterThermostatDevice::setTargetTemperature(double temperature)
{
    _target = temperature;
    int16_t value = toSetpoint(temperature);
    if (_heating)
    {
        _heatSetpoint = value;
        updateAttribute(Thermostat::Id, Thermostat::Attributes::OccupiedHeatingSetpoint::Id, esp_matter_int16(value));
    }
    if (_cooling)
    {
        _coolSetpoint = value;
        updateAttribute(Thermostat::Id, Thermostat::Attributes::OccupiedCoolingSetpoint::Id, esp_matter_int16(value));
    }
}

void MatterThermostatDevice::setCurrentTemperature(double temperature)
{
    _current = temperature;
    int16_t value;
    esp_matter_attr_val_t val = MatterConvert::celsiusToMatter(temperature, value) ? esp_matter_nullable_int16(value) : esp_matter_nullable_int16(nullable<int16_t>());
    updateAttribute(Thermostat::Id, Thermostat::Attributes::LocalTemperature::Id, val);
}

void MatterThermostatDevice::setMode(ThermostatMode mode)
{
    _mode = (uint8_t)mode;
    _systemMode = MatterConvert::knxModeToSystemMode(_mode);
    updateAttribute(Thermostat::Id, Thermostat::Attributes::SystemMode::Id, esp_matter_enum8(_systemMode));
}

void MatterThermostatDevice::setCurrentState(ThermostatCurrentState currentState)
{
    _state = (uint8_t)currentState;
    updateAttribute(Thermostat::Id, Thermostat::Attributes::ThermostatRunningState::Id, esp_matter_bitmap16(MatterConvert::runningState(_state)));
}

void MatterThermostatDevice::pushState()
{
    setTargetTemperature(_target);
    setCurrentTemperature(_current);
    setMode((ThermostatMode)_mode);
    setCurrentState((ThermostatCurrentState)_state);
}

// CHIP task
bool MatterThermostatDevice::isKnxAttribute(uint32_t clusterId, uint32_t attributeId)
{
    return clusterId == Thermostat::Id &&
           (attributeId == Thermostat::Attributes::OccupiedHeatingSetpoint::Id ||
            attributeId == Thermostat::Attributes::OccupiedCoolingSetpoint::Id ||
            attributeId == Thermostat::Attributes::SystemMode::Id);
}

// Matter -> KNX (OpenBUS loop)
bool MatterThermostatDevice::processPending()
{
    esp_matter_attr_val_t heat = esp_matter_invalid(nullptr), cool = esp_matter_invalid(nullptr), mode = esp_matter_invalid(nullptr);
    if (!readAttribute(Thermostat::Id, Thermostat::Attributes::SystemMode::Id, mode) ||
        (_heating && !readAttribute(Thermostat::Id, Thermostat::Attributes::OccupiedHeatingSetpoint::Id, heat)) ||
        (_cooling && !readAttribute(Thermostat::Id, Thermostat::Attributes::OccupiedCoolingSetpoint::Id, cool)))
        return false;

    if (mode.val.u8 != _systemMode)
    {
        _systemMode = mode.val.u8;
        uint8_t knxMode;
        if (MatterConvert::systemModeToKnxMode(mode.val.u8, knxMode) && _channel->commandMode(this, (ThermostatMode)knxMode))
            _mode = knxMode;
        else
            setMode((ThermostatMode)_mode); // not possible with this configuration: back to the KNX mode
    }

    // a changed setpoint is the new KNX target (cooling first in cooling mode, when both changed)
    bool heatChanged = _heating && heat.val.i16 != _heatSetpoint;
    bool coolChanged = _cooling && cool.val.i16 != _coolSetpoint;
    if (heatChanged || coolChanged)
    {
        int16_t setpoint = coolChanged && (!heatChanged || _systemMode == 3) ? cool.val.i16 : heat.val.i16;
        double temperature = MatterConvert::matterToCelsius(setpoint);
        _channel->commandTargetTemperature(this, temperature);
        setTargetTemperature(temperature); // the other setpoint follows
    }
    return true;
}

#endif

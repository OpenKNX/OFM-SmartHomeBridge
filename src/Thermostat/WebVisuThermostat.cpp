#ifndef SMARTHOMEBRIDGE_DEVICESONLY

#include "WebVisuThermostat.h"

int16_t WebVisuThermostat::toTenth(double value)
{
    const double tenth = value * 10.0 + (value < 0 ? -0.5 : 0.5);
    if (tenth > 32767.0)
        return 32767;
    if (tenth < -32768.0)
        return -32768;
    return (int16_t)tenth;
}

void WebVisuThermostat::setTargetTemperature(double temperature)
{
    _target = toTenth(temperature);
    webVisuChanged(_channel);
}

void WebVisuThermostat::setCurrentTemperature(double temperature)
{
    _current = toTenth(temperature);
    webVisuChanged(_channel);
}

void WebVisuThermostat::setMode(ThermostatMode mode)
{
    _mode = (uint8_t)mode;
    webVisuChanged(_channel);
}

void WebVisuThermostat::setCurrentState(ThermostatCurrentState currentState)
{
    _currentState = (uint8_t)currentState;
    webVisuChanged(_channel);
}

size_t WebVisuThermostat::webVisuEncodeState(uint8_t* buf, size_t maxLen) const
{
    if (maxLen < 6)
        return 0;
    buf[0] = (uint8_t)_target;
    buf[1] = (uint8_t)((uint16_t)_target >> 8);
    buf[2] = (uint8_t)_current;
    buf[3] = (uint8_t)((uint16_t)_current >> 8);
    buf[4] = _mode;
    buf[5] = _currentState;
    return 6;
}

bool WebVisuThermostat::webVisuCommand(uint8_t op, const uint8_t* args, size_t len)
{
    if (_channel == nullptr)
        return false;
    if (op == WebVisuProtocol::OpTarget && len >= 2)
    {
        const int16_t tenth = (int16_t)((uint16_t)args[0] | ((uint16_t)args[1] << 8));
        _channel->commandTargetTemperature(this, tenth / 10.0);
        return true;
    }
    if (op == WebVisuProtocol::OpMode && len >= 1 && args[0] <= ThermostatModeAutoHeatingCooling)
    {
        _channel->commandMode(this, (ThermostatMode)args[0]);
        return true;
    }
    return false;
}

#endif

#pragma once
#ifndef SMARTHOMEBRIDGE_DEVICESONLY

#include "KnxChannelThermostat.h"
#include "../WebVisuWidgetBase.h"

class WebVisuThermostat : public ThermostatBridge, public WebVisuWidgetBase
{
  public:
    explicit WebVisuThermostat(WebVisuBridge* webVisuBridge) : WebVisuWidgetBase(webVisuBridge) {}

    virtual void setTargetTemperature(double temperature) override;
    virtual void setCurrentTemperature(double temperature) override;
    virtual void setMode(ThermostatMode mode) override;
    virtual void setCurrentState(ThermostatCurrentState currentState) override;
    virtual uint8_t webVisuKind() const override { return WebVisuProtocol::KindThermostat; }
    virtual size_t webVisuEncodeState(uint8_t* buf, size_t maxLen) const override;
    virtual bool webVisuCommand(uint8_t op, const uint8_t* args, size_t len) override;

  private:
    int16_t _target = 0;  // 0.1 degree
    int16_t _current = 0; // 0.1 degree
    uint8_t _mode = ThermostatModeOff;
    uint8_t _currentState = ThermostatCurrentStateOff;

    static int16_t toTenth(double value);
};

#endif

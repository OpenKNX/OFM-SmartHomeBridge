#pragma once
#if !defined(SMARTHOMEBRIDGE_DEVICESONLY) && defined(OPENBUS_MATTER)

#include "../MatterBridge.h"
#include "KnxChannelThermostat.h"
#include "../MatterConvert.h"

// Thermostat (50) as Matter bridged device: Thermostat (0x0301).
//  - Features Heating / Cooling from the ETS configuration (ParamBRI_CHThermostatMode), Auto when both are on
//    (MinSetpointDeadBand 0, so heating and cooling setpoint may be equal).
//  - KNX has one target temperature: it is shown as OccupiedHeatingSetpoint and OccupiedCoolingSetpoint. A setpoint
//    written by the controller is sent as the KNX target temperature, the other setpoint follows it.
//  - SystemMode Off / Heat / Cool / Auto <-> KNX mode, ThermostatRunningState from the KNX current state,
//    LocalTemperature from the KNX current temperature. Setpoint limits 5..35 °C.
class MatterThermostatDevice : public ThermostatBridge, public MatterBridgedDevice
{
    bool _heating = true;
    bool _cooling = false;
    double _target = 20;
    double _current = NAN;
    uint8_t _mode = 0;         // KNX ThermostatMode
    uint8_t _state = 0;        // KNX ThermostatCurrentState
    int16_t _heatSetpoint = 2000;
    int16_t _coolSetpoint = 2000;
    uint8_t _systemMode = 0;   // SystemMode known to the bridge
    static int16_t toSetpoint(double celsius);
protected:
    void setup(uint8_t _channelIndex) override;
    uint32_t matterDeviceTypeId() override;
    uint8_t matterVariant() override { return (_heating ? 1 : 0) | (_cooling ? 2 : 0); } // thermostat features
    esp_err_t addDeviceType(esp_matter::endpoint_t* endpoint) override;
    bool isKnxAttribute(uint32_t clusterId, uint32_t attributeId) override;
    bool processPending() override;
    void pushState() override;
public:
    static constexpr int16_t SetpointMin = 500;  // 5 °C
    static constexpr int16_t SetpointMax = 3500; // 35 °C
    MatterThermostatDevice(MatterBridge* bridge, uint8_t channelIndex);
    ~MatterThermostatDevice();
    const char* matterTypeName() override;
    void setTargetTemperature(double temperature) override;
    void setCurrentTemperature(double temperature) override;
    void setMode(ThermostatMode mode) override;
    void setCurrentState(ThermostatCurrentState currentState) override;
};

#endif

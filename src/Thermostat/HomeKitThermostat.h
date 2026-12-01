#pragma once
#if !defined(SMARTHOMEBRIDGE_DEVICESONLY) && !defined(OPENBUS_MATTER)
#include "../HomeKitSdk/HomeKitSdk.h"
#include "KnxChannelThermostat.h"

class HomeKitThermostat : public ThermostatBridge
{
    int device;
    HomeKit::Characteristic::CurrentHeatingCoolingState *currentHeaterCoolerState;
    HomeKit::Characteristic::TargetHeatingCoolingState *targetHeaterCoolerState;
    HomeKit::Characteristic::CurrentTemperature *currentTemperature;
    HomeKit::Characteristic::TargetTemperature *targetTemperature;
    HomeKit::Characteristic::TemperatureDisplayUnits *temperatureDisplayUnits;
    class ServiceImplementation : public HomeKit::Service::Thermostat
    {
        HomeKitThermostat* parent;
        bool update() override
        {
            return parent->update();
        }
    public:
        ServiceImplementation(HomeKitThermostat* parent) : parent(parent)
        {
        }
    };
public:
    HomeKitThermostat(int device);
    virtual void setup(uint8_t _channelIndex) override;

    boolean update();
    virtual void setTargetTemperature(double temperature) override;
    virtual void setCurrentTemperature(double temperature) override;
    virtual void setMode(ThermostatMode mode) override;
    virtual void setCurrentState(ThermostatCurrentState state) override;
};

#endif
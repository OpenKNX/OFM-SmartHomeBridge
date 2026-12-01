#pragma once
#if !defined(SMARTHOMEBRIDGE_DEVICESONLY) && !defined(OPENBUS_MATTER)

// Thin object layer over the Espressif HomeKit SDK (esp-homekit-sdk).
//
// It keeps the programming model of HomeSpan, which was used before:
//   new HomeKit::Accessory(aid, name);           // like new SpanAccessory(aid) + AccessoryInformation
//   new MyService(this);                         // derived from HomeKit::Service::xxx, update() is called on writes
//   power = new HomeKit::Characteristic::On();   // added to the last created service
//   power->updated(), power->getNewVal(), power->getVal(), power->setVal(x)
//
// The instance ids (iid) are assigned in the same order as HomeSpan did (service, then its characteristics,
// counting from 1 per accessory; AccessoryInformation = 1, Identify = 2, Name = 3). With the accessory ids
// (aid) unchanged, HomeKit keeps rooms, scenes and automations of devices that were paired with HomeSpan.
//
// Threading: update() runs in the HAP httpd task, setVal() can be called from any task (as with HomeSpan).

#include <Arduino.h>
#include <type_traits>
#include <hap.h>
#include <hap_apple_chars.h>
#include <hap_apple_servs.h>
#include "../MemoryAllocator.h"

namespace HomeKit
{
    class ServiceBase;
    class CharacteristicBase;

    class Accessory
    {
        friend class ServiceBase;
        friend class CharacteristicBase;

        hap_acc_t* _ha = nullptr;
        int32_t _nextIid = 1;
        static Accessory* _current;

      public:
        static void* operator new(size_t size) { return HS_MALLOC(size); }
        static void operator delete(void* ptr) { free(ptr); }

        /// aid 1 is the bridge itself (primary accessory, must be created first), all others are bridged accessories
        Accessory(int32_t aid, const char* name, hap_cid_t category = HAP_CID_BRIDGE);
        hap_acc_t* handle() const { return _ha; }
    };

    class ServiceBase
    {
        friend class Accessory;
        friend class CharacteristicBase;

        hap_serv_t* _hs = nullptr;
        CharacteristicBase* _firstCharacteristic = nullptr;
        static ServiceBase* _current;

        CharacteristicBase* find(hap_char_t* hc);
        static int writeCallback(hap_write_data_t writeData[], int count, void* servicePriv, void* writePriv);

      protected:
        ServiceBase(const char* uuid);

      public:
        static void* operator new(size_t size) { return HS_MALLOC(size); }
        static void operator delete(void* ptr) { free(ptr); }
        virtual ~ServiceBase() {}

        /// Called when a controller writes characteristics of this service. Inside, updated() / getNewVal()
        /// show the written values. Return false to reject the write (the values are not taken over).
        virtual bool update() { return true; }
        hap_serv_t* handle() const { return _hs; }
    };

    class CharacteristicBase
    {
        friend class ServiceBase;

        hap_char_t* _hc = nullptr;
        CharacteristicBase* _next = nullptr;
        hap_val_t _newVal = {};
        bool _updated = false;
        float _minValue;
        float _maxValue;

        double toDouble(const hap_val_t& value) const;
        void setValue(double value);

        template <typename T>
        static T convert(double value)
        {
            if constexpr (std::is_floating_point<T>::value)
                return (T)value;
            else
                return (T)(long long)value;
        }

      protected:
        CharacteristicBase(hap_char_t* hc, float min, float max);

      public:
        static void* operator new(size_t size) { return HS_MALLOC(size); }
        static void operator delete(void* ptr) { free(ptr); }
        virtual ~CharacteristicBase() {}

        /// true while update() of the service runs and this characteristic was written by the controller
        bool updated() const { return _updated; }

        template <typename T = int>
        T getVal() const { return convert<T>(toDouble(*hap_char_get_val(_hc))); }

        /// The written value inside update(), otherwise the current value
        template <typename T = int>
        T getNewVal() const { return convert<T>(_updated ? toDouble(_newVal) : toDouble(*hap_char_get_val(_hc))); }

        /// Sets the value and notifies the controllers (values out of range are limited to the range)
        template <typename T>
        void setVal(T value) { setValue((double)value); }

        void setRange(float min, float max, float step);
        hap_char_t* handle() const { return _hc; }
    };

    namespace Service
    {
#define HOMEKIT_SERVICE(NAME, UUID)                    \
    class NAME : public ServiceBase                    \
    {                                                  \
      public:                                          \
        NAME() : ServiceBase(UUID) {}                  \
    };

        HOMEKIT_SERVICE(LightBulb, HAP_SERV_UUID_LIGHTBULB)
        HOMEKIT_SERVICE(Switch, HAP_SERV_UUID_SWITCH)
        HOMEKIT_SERVICE(Outlet, HAP_SERV_UUID_OUTLET)
        HOMEKIT_SERVICE(Thermostat, HAP_SERV_UUID_THERMOSTAT)
        HOMEKIT_SERVICE(WindowCovering, HAP_SERV_UUID_WINDOW_COVERING)
        HOMEKIT_SERVICE(TemperatureSensor, HAP_SERV_UUID_TEMPERATURE_SENSOR)
        HOMEKIT_SERVICE(HumiditySensor, HAP_SERV_UUID_HUMIDITY_SENSOR)
        HOMEKIT_SERVICE(LightSensor, HAP_SERV_UUID_LIGHT_SENSOR)
        HOMEKIT_SERVICE(ContactSensor, HAP_SERV_UUID_CONTACT_SENSOR)
        HOMEKIT_SERVICE(MotionSensor, HAP_SERV_UUID_MOTION_SENSOR)
        HOMEKIT_SERVICE(OccupancySensor, HAP_SERV_UUID_OCCUPANCY_SENSOR)
        HOMEKIT_SERVICE(LeakSensor, HAP_SERV_UUID_LEAK_SENSOR)
        HOMEKIT_SERVICE(SmokeSensor, HAP_SERV_UUID_SMOKE_SENSOR)
        HOMEKIT_SERVICE(CarbonDioxideSensor, HAP_SERV_UUID_CARBON_DIOXIDE_SENSOR)
        HOMEKIT_SERVICE(CarbonMonoxideSensor, HAP_SERV_UUID_CARBON_MONOXIDE_SENSOR)
        HOMEKIT_SERVICE(Fan, HAP_SERV_UUID_FAN_V2) // HomeSpan Service::Fan is the Fan v2 service (B7)
        HOMEKIT_SERVICE(Door, HAP_SERV_UUID_DOOR)
        HOMEKIT_SERVICE(Window, HAP_SERV_UUID_WINDOW)
        HOMEKIT_SERVICE(GarageDoorOpener, HAP_SERV_UUID_GARAGE_DOOR_OPENER)
        HOMEKIT_SERVICE(LockMechanism, HAP_SERV_UUID_LOCK_MECHANISM)

#undef HOMEKIT_SERVICE
    } // namespace Service

    namespace Characteristic
    {
        // Default values and ranges as defined by HomeSpan (Span.h), the ranges match the Apple profiles of the SDK
#define HOMEKIT_CHARACTERISTIC(NAME, CREATE, TYPE, DEFAULT, MIN, MAX)               \
    class NAME : public CharacteristicBase                                          \
    {                                                                               \
      public:                                                                       \
        NAME(TYPE value = DEFAULT) : CharacteristicBase(CREATE(value), MIN, MAX) {} \
    };

        HOMEKIT_CHARACTERISTIC(On, hap_char_on_create, bool, false, 0, 1)
        HOMEKIT_CHARACTERISTIC(Brightness, hap_char_brightness_create, int, 0, 0, 100)
        HOMEKIT_CHARACTERISTIC(Hue, hap_char_hue_create, float, 0, 0, 360)
        HOMEKIT_CHARACTERISTIC(Saturation, hap_char_saturation_create, float, 0, 0, 100)
        HOMEKIT_CHARACTERISTIC(CurrentHeatingCoolingState, hap_char_current_heating_cooling_state_create, uint8_t, 0, 0, 2)
        HOMEKIT_CHARACTERISTIC(TargetHeatingCoolingState, hap_char_target_heating_cooling_state_create, uint8_t, 0, 0, 3)
        HOMEKIT_CHARACTERISTIC(TargetTemperature, hap_char_target_temperature_create, float, 16, 10, 38)
        HOMEKIT_CHARACTERISTIC(TemperatureDisplayUnits, hap_char_temperature_display_units_create, uint8_t, 0, 0, 1)
        HOMEKIT_CHARACTERISTIC(CurrentPosition, hap_char_current_position_create, uint8_t, 0, 0, 100)
        HOMEKIT_CHARACTERISTIC(TargetPosition, hap_char_target_position_create, uint8_t, 0, 0, 100)
        HOMEKIT_CHARACTERISTIC(PositionState, hap_char_position_state_create, uint8_t, 2, 0, 2)
        HOMEKIT_CHARACTERISTIC(CurrentHorizontalTiltAngle, hap_char_current_horizontal_tilt_angle_create, int, 0, -90, 90)
        HOMEKIT_CHARACTERISTIC(TargetHorizontalTiltAngle, hap_char_target_horizontal_tilt_angle_create, int, 0, -90, 90)
        HOMEKIT_CHARACTERISTIC(CurrentRelativeHumidity, hap_char_current_relative_humidity_create, float, 0, 0, 100)
        HOMEKIT_CHARACTERISTIC(CurrentAmbientLightLevel, hap_char_current_ambient_light_level_create, float, 1, 0.0001f, 100000)
        HOMEKIT_CHARACTERISTIC(ContactSensorState, hap_char_contact_sensor_state_create, uint8_t, 1, 0, 1)
        HOMEKIT_CHARACTERISTIC(MotionDetected, hap_char_motion_detected_create, bool, false, 0, 1)
        HOMEKIT_CHARACTERISTIC(OccupancyDetected, hap_char_occupancy_detected_create, uint8_t, 0, 0, 1)
        HOMEKIT_CHARACTERISTIC(LeakDetected, hap_char_leak_detected_create, uint8_t, 0, 0, 1)
        HOMEKIT_CHARACTERISTIC(SmokeDetected, hap_char_smoke_detected_create, uint8_t, 0, 0, 1)
        HOMEKIT_CHARACTERISTIC(CarbonDioxideDetected, hap_char_carbon_dioxide_detected_create, uint8_t, 0, 0, 1)
        HOMEKIT_CHARACTERISTIC(CarbonMonoxideDetected, hap_char_carbon_monoxide_detected_create, uint8_t, 0, 0, 1)
        HOMEKIT_CHARACTERISTIC(Active, hap_char_active_create, uint8_t, 0, 0, 1)
        HOMEKIT_CHARACTERISTIC(CurrentFanState, hap_char_current_fan_state_create, uint8_t, 1, 0, 2)
        HOMEKIT_CHARACTERISTIC(TargetFanState, hap_char_target_fan_state_create, uint8_t, 1, 0, 1)
        HOMEKIT_CHARACTERISTIC(CurrentDoorState, hap_char_current_door_state_create, uint8_t, 1, 0, 4)
        HOMEKIT_CHARACTERISTIC(TargetDoorState, hap_char_target_door_state_create, uint8_t, 1, 0, 1)
        HOMEKIT_CHARACTERISTIC(ObstructionDetected, hap_char_obstruction_detect_create, bool, false, 0, 1)

#undef HOMEKIT_CHARACTERISTIC

        // HomeSpan sent values below 0 °C although its range started at 0, the SDK rejects values out of range:
        // the range starts at -270 °C so that outside temperatures keep working
        class CurrentTemperature : public CharacteristicBase
        {
          public:
            CurrentTemperature(float value = 0);
        };

        class LockCurrentState : public CharacteristicBase
        {
          public:
            enum Value_t
            {
                UNLOCKED = 0,
                LOCKED = 1,
                JAMMED = 2,
                UNKNOWN = 3
            };
            LockCurrentState(uint8_t value = UNLOCKED) : CharacteristicBase(hap_char_lock_current_state_create(value), 0, 3) {}
        };

        class LockTargetState : public CharacteristicBase
        {
          public:
            enum Value_t
            {
                UNLOCK = 0,
                LOCK = 1
            };
            LockTargetState(uint8_t value = UNLOCK) : CharacteristicBase(hap_char_lock_target_state_create(value), 0, 1) {}
        };
    } // namespace Characteristic
} // namespace HomeKit

#endif

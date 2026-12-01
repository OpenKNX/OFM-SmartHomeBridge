#if !defined(SMARTHOMEBRIDGE_DEVICESONLY) && !defined(OPENBUS_MATTER)
#include "HomeKitAlarm.h"

HomeKitAlarm::HomeKitAlarm(int device) :
    device(device)
{
}

void HomeKitAlarm::createAccessory()
{
    new HomeKit::Accessory(device, _channel->getNameInUTF8());
}

void HomeKitAlarm::setup(uint8_t _channelIndex)
{
    switch (_channel->getAlarmType())
    {
        case AlarmType::AlarmTypeContact:
            createAccessory();
            new HomeKit::Service::ContactSensor();
            currentValue = new HomeKit::Characteristic::ContactSensorState(0);
            break;
        case AlarmType::AlarmTypeMotion:
            createAccessory();
            new HomeKit::Service::MotionSensor();
            currentValue = new HomeKit::Characteristic::MotionDetected();
            break;
        case AlarmType::AlarmTypeOccupancy:
            createAccessory();
            new HomeKit::Service::OccupancySensor();
            currentValue = new HomeKit::Characteristic::OccupancyDetected();
            break;
        case AlarmType::AlarmTypeLeak:
            createAccessory();
            new HomeKit::Service::LeakSensor();
            currentValue = new HomeKit::Characteristic::LeakDetected();
            break;
        case AlarmType::AlarmTypeSmoke:
            createAccessory();
            new HomeKit::Service::SmokeSensor();
            currentValue = new HomeKit::Characteristic::SmokeDetected();
            break;
        case AlarmType::AlarmTypeCarbonDioxid:
            createAccessory();
            new HomeKit::Service::CarbonDioxideSensor();
            currentValue = new HomeKit::Characteristic::CarbonDioxideDetected();
            break;
        case AlarmType::AlarmTypeCarbonMonoxid:
            createAccessory();
            new HomeKit::Service::CarbonMonoxideSensor();
            currentValue = new HomeKit::Characteristic::CarbonMonoxideDetected();
            break;
        default:
            Serial.print("Unkown Sensor Type ");
            Serial.print(_channel->getAlarmType());
        break;
    }
}

void HomeKitAlarm::setDetected(bool value)
{
    if (currentValue != nullptr)
        currentValue->setVal(value ? 1 : 0);
}

#endif
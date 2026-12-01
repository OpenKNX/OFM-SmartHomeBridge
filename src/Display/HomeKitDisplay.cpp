#if !defined(SMARTHOMEBRIDGE_DEVICESONLY) && !defined(OPENBUS_MATTER)

#include "HomeKitDisplay.h"

HomeKitDisplay::HomeKitDisplay(int device) :
    device(device)
{
}

void HomeKitDisplay::createAccessory()
{
    switch (_channel->getDisplayType())
    {
        case DisplayType::DisplayTypeTemperature:
        case DisplayType::DisplayTypeHumidity:
        case DisplayType::DisplayTypeLux:
        {
            new HomeKit::Accessory(device, _channel->getNameInUTF8());
        }
        break;
    }
}

void HomeKitDisplay::setup(uint8_t _channelIndex)
{
    switch (_channel->getDisplayType())
    {
        case DisplayType::DisplayTypeTemperature:
            createAccessory();
            new HomeKit::Service::TemperatureSensor();
            currentValue = new HomeKit::Characteristic::CurrentTemperature();
            break;
        case DisplayType::DisplayTypeHumidity:
            createAccessory();
            new HomeKit::Service::HumiditySensor();
            currentValue = new HomeKit::Characteristic::CurrentRelativeHumidity();
            break;
        case DisplayType::DisplayTypeLux:
            createAccessory();
            new HomeKit::Service::LightSensor();
            currentValue = new HomeKit::Characteristic::CurrentAmbientLightLevel();
            break;
        default:
            Serial.print("Unkown Display Type ");
            Serial.print(_channel->getDisplayType());
        break;
    }
}

void HomeKitDisplay::setValue(double value)
{
    if (currentValue != nullptr)
        currentValue->setVal(value);
}

void HomeKitDisplay::setValue(const char* value)
{
  
}

#endif

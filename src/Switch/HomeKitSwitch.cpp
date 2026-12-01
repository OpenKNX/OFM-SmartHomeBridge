#if !defined(SMARTHOMEBRIDGE_DEVICESONLY) && !defined(OPENBUS_MATTER)

#include "HomeKitSwitch.h"

HomeKitSwitch::HomeKitSwitch(int device) :
    device(device)
{
}


void HomeKitSwitch::setup(uint8_t _channelIndex)
{
    new HomeKit::Accessory(device, _channel->getNameInUTF8());
    switch (ParamBRI_CHDeviceType)
    {
        case 10: 
          new ServiceImplementationSwitch(this);
          break;
        case 11: 
          new ServiceImplementationOutlet(this);
          break;
        case 20:
          new ServiceImplementationLightBulb(this);
          break;
    }
    power = new HomeKit::Characteristic::On();
}

boolean HomeKitSwitch::update()
{
    if (power->updated())
        _channel->commandPower(this, power->getNewVal());
    return (true);
}

void HomeKitSwitch::setPower(bool value)
{
    power->setVal(value);
}
#endif

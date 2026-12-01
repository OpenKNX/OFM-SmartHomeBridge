#if !defined(SMARTHOMEBRIDGE_DEVICESONLY) && !defined(OPENBUS_MATTER)

#include "HomeKitMedia.h"
#if 0
HomeKitMedia::HomeKitMedia(int device) :
    device(device)
{
}

void HomeKitMedia::setup(uint8_t _channelIndex)
{
    new HomeKit::Accessory(device, _channel->getNameInUTF8());
    new ServiceImplementation(this);
        power = new HomeKit::Characteristic::On();
        level = new HomeKit::Characteristic::Brightness();
}

boolean HomeKitMedia::update()
{
    if (level->updated())
        _channel->commandBrightness(this, level->getNewVal());
    else if (power->updated())
        _channel->commandPower(this, power->getNewVal());
    return true;
}


void HomeKitMedia::setBrightness(uint8_t brightness)
{
    if (brightness < 0)
        brightness = 0;
    if (brightness > 100)
        brightness = 100;

    if (brightness == 0)
    {
        power->setVal(false);
    }
    else
    {
        level->setVal(brightness);
        power->setVal(true);
    }
}

#endif
#endif

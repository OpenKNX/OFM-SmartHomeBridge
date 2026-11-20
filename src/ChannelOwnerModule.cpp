#include "ChannelOwnerModule.h"
#include "KnxChannelBase.h"

void ChannelOwnerModule::setNumberOfChannels(uint8_t numberOfChannels)
{
    _numberOfChannels = numberOfChannels;

    if (_numberOfChannels > 0)
    {
        _pChannels = new OpenBUS::Channel *[numberOfChannels]();
    }
}

ChannelOwnerModule::~ChannelOwnerModule()
{
    if (_pChannels != nullptr)
    {
        delete[] _pChannels;
        _pChannels = nullptr;
    }
}

/*
 * Called during startup after initialization of all modules is completed.
 * Useful for init interrupts on core0
 */
void ChannelOwnerModule::setup(bool configured)
{
    OpenBUS::Module::setup(configured);
}

OpenBUS::Channel *ChannelOwnerModule::createChannel(uint8_t _channelIndex /* this parameter is used in macros, do not rename */)
{
    return nullptr;
}

void ChannelOwnerModule::setup()
{
    OpenBUS::Module::setup();
}

std::string toHexString(const uint8_t* data) 
{
    std::string result;
    for (size_t i = 0; i < 200; i++) {
        auto c = data[i];
        if (c == 0) break;
        if (i > 0) result += " ";
        char hex_str[4];
        sprintf(hex_str, "%02X", (int) c);
        result += hex_str;
    }
    return result;
}

void ChannelOwnerModule::createChannels()
{
    if (_pChannels != nullptr)
    {
        logDebugP("Setting up %d channels", _numberOfChannels);
        for (uint8_t _channelIndex = 0; _channelIndex < _numberOfChannels; _channelIndex++)
        {
            logDebugP("Create channel %d", _channelIndex);
            logIndentUp();
            auto channel = (KnxChannelBase*)createChannel(_channelIndex);
            _pChannels[_channelIndex] = channel;
            logIndentDown();
        }
        for (uint8_t _channelIndex = 0; _channelIndex < _numberOfChannels; _channelIndex++)
        {
            OpenBUS::Channel *channel = _pChannels[_channelIndex];
            if (channel != nullptr)
            {
                logDebugP("Init channel %d", _channelIndex);
                logIndentUp();
                channel->init();
                logIndentDown();

                logDebugP("Setup channel %d - setup(true)", _channelIndex);
                logIndentUp();
                channel->setup(true);
                logIndentDown();

                logInfoP("Setup channel %d - setup()", _channelIndex);
                logIndentUp();
                channel->setup();
                logIndentDown();
            }
        }
    }
}

/*
 * Module logic for core0
 */
void ChannelOwnerModule::loop(bool configured)
{
    OpenBUS::Module::loop(configured);
    if (_pChannels != nullptr)
    {

        // uint8_t processed = 0;
        // while (openbus.freeLoopIterate(_numberOfChannels, _currentChannel, processed))
        // {
        //     uint8_t _channelIndex = _currentChannel -1;
        //     OpenBUS::Channel* channel = _pChannels[_channelIndex];
        //     if (channel != nullptr)
        //     {
        //         channel->loop(configured);
        //     }
        // }

        for (uint8_t _channelIndex = 0; _channelIndex < _numberOfChannels; _channelIndex++)
        {
            OpenBUS::Channel *channel = _pChannels[_channelIndex];
            if (channel != nullptr)
            {
                channel->loop(configured);
            }
        }
    }
}

uint16_t ChannelOwnerModule::getNumberOfUsedChannels()
{
    uint16_t activeChannels = 0;
    if (_pChannels != nullptr)
    {
        for (uint8_t _channelIndex = 0; _channelIndex < _numberOfChannels; _channelIndex++)
        {
            OpenBUS::Channel *channel = _pChannels[_channelIndex];
            if (channel != nullptr)
                activeChannels++;
        }
    }
    return activeChannels;
}

void ChannelOwnerModule::loop()
{
    OpenBUS::Module::loop();
    if (_pChannels != nullptr)
    {
        for (uint8_t _channelIndex = 0; _channelIndex < _numberOfChannels; _channelIndex++)
        {
            OpenBUS::Channel *channel = _pChannels[_channelIndex];
            if (channel != nullptr)
                channel->loop();
        }
    }
}

#ifdef OPENBUS_DUALCORE
/*
 * Called during startup after setup() completed
 * Useful for init interrupts on core1
 */
void ChannelOwnerModule::ChannelOwnerModule::setup1(bool configured)
{
    OpenBUS::Module::setup1(configured);
    if (_pChannels != nullptr)
    {
        for (uint8_t _channelIndex = 0; _channelIndex < _numberOfChannels; _channelIndex++)
        {
            OpenBUS::Channel *channel = _pChannels[_channelIndex];
            if (channel != nullptr)
            {
                channel->setup1(configured);
            }
        }
    }
}
void ChannelOwnerModule::ChannelOwnerModule::setup1()
{
    OpenBUS::Module::setup1();
    if (_pChannels != nullptr)
    {
        for (uint8_t _channelIndex = 0; _channelIndex < _numberOfChannels; _channelIndex++)
        {
            OpenBUS::Channel *channel = _pChannels[_channelIndex];
            if (channel != nullptr)
            {
                channel->setup1();
            }
        }
    }
}
/*
 * Module logic for core1
 */
void ChannelOwnerModule::loop1(bool configured)
{
    OpenBUS::Module::loop1(configured);
    if (_pChannels != nullptr)
    {
        for (uint8_t _channelIndex = 0; _channelIndex < _numberOfChannels; _channelIndex++)
        {
            OpenBUS::Channel *channel = _pChannels[_channelIndex];
            if (channel != nullptr)
            {
                channel->loop1(configured);
            }
        }
    }
}
void ChannelOwnerModule::loop1()
{
    OpenBUS::Module::loop1();
    if (_pChannels != nullptr)
    {
        for (uint8_t _channelIndex = 0; _channelIndex < _numberOfChannels; _channelIndex++)
        {
            OpenBUS::Channel *channel = _pChannels[_channelIndex];
            if (channel != nullptr)
            {
                channel->loop1();
            }
        }
    }
}
#endif

#if (MASK_VERSION & 0x0900) != 0x0900 // Coupler do not have GroupObjects
/*
 * Called on incoming/changing GroupObject
 * @param GroupObject
 */
void ChannelOwnerModule::processInputKo(GroupObject &ko)
{
    OpenBUS::Module::processInputKo(ko);
    if (_pChannels != nullptr)
    {
        for (uint8_t _channelIndex = 0; _channelIndex < _numberOfChannels; _channelIndex++)
        {
            OpenBUS::Channel *channel = _pChannels[_channelIndex];
            if (channel != nullptr)
            {
                channel->processInputKo(ko);
            }
        }
    }
}
#endif
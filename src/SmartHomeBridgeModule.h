#pragma once
#include "OpenBUS.h"
#include "ChannelOwnerModule.h"
#include "KnxChannelBase.h"
#include "Component.h"

#include "BridgeBase.h"

#ifndef SMARTHOMEBRIDGE_DEVICESONLY
    #if !defined(ARDUINO_ARCH_ESP32)
    #error Your archetecture is not supported by the smart home brigde. Currently only ESP32 is supported.
    #endif
#endif


class SmartHomeBridgeModule : public ChannelOwnerModule
{
    private:
        const char* _utf8Name = nullptr;
        DynamicPointerArray<BridgeBase>* bridgeInterfaces = nullptr;
        volatile bool started = false;
        void startBridge();
    protected:
        virtual const std::string name() override;
        virtual const std::string version() override;
        virtual void showInformations() override;
 
        virtual void setup(bool configured) override;
        virtual void setup() override;
        virtual void loop() override;
#ifdef OPENBUS_DUALCORE
        virtual void loop1() override;
#endif
        virtual void processInputKo(GroupObject &ko) override;
        virtual OpenBUS::Channel* createChannel(uint8_t _channelIndex /* this parameter is used in macros, do not rename */); 
    public:
        SmartHomeBridgeModule();
        ~SmartHomeBridgeModule();
        const char* getDevicTypeName();
        KnxChannelBase* getChannel(uint8_t channelIndex);
        void addBridge(BridgeBase* bridge);
        const char* getNameInUTF8();
        bool processCommand(const std::string cmd, bool diagnoseKo) override;
        void showHelp() override;
};

extern SmartHomeBridgeModule openbusSmartHomeBridgeModule;
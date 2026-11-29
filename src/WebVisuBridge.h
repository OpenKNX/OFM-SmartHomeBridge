#pragma once
#ifndef SMARTHOMEBRIDGE_DEVICESONLY

#include <atomic>
#include <cstddef>
#include <cstdint>

#include "SmartHomeBridgeModule.h"

class WebVisuWidgetBase;

// Web visualisation: single page app at /visu on the OpenBUS webserver.
// The page and its device list are streamed one device at a time, the state travels
// binary over the UI socket (/openbus/ws, key "visu"). See doc/WebVisu.md.
class WebVisuBridge : public BridgeBase
{
  public:
    virtual SwitchBridge* createSwitch(KnxChannelSwitch& channel, uint8_t _channelIndex /* this parameter is used in macros, do not rename */, uint8_t deviceType) override;
    virtual DimmerBridge* createDimmer(KnxChannelDimmer& channel, uint8_t _channelIndex /* this parameter is used in macros, do not rename */, uint8_t deviceType) override;
    virtual RGBBridge* createRGB(KnxChannelRGB& channel, uint8_t _channelIndex /* this parameter is used in macros, do not rename */, uint8_t deviceType) override;
    virtual SceneBridge* createScene(KnxChannelScene& channel, uint8_t _channelIndex /* this parameter is used in macros, do not rename */, uint8_t deviceType) override;
    virtual RolladenBridge* createJalousien(KnxChannelJalousie& channel, uint8_t _channelIndex /* this parameter is used in macros, do not rename */, uint8_t deviceType) override;
    virtual RolladenBridge* createRolladen(KnxChannelRolladen& channel, uint8_t _channelIndex /* this parameter is used in macros, do not rename */, uint8_t deviceType) override;
    virtual ThermostatBridge* createThermostat(KnxChannelThermostat& channel, uint8_t _channelIndex /* this parameter is used in macros, do not rename */, uint8_t deviceType) override;
    virtual DeviceBridge* createDisplay(KnxChannelDisplay& channel, uint8_t _channelIndex /* this parameter is used in macros, do not rename */, uint8_t deviceType) override;
    virtual AlarmBridge* createSensor(KnxChannelAlarm& channel, uint8_t _channelIndex /* this parameter is used in macros, do not rename */, uint8_t deviceType) override;
    virtual FanBridge* createFan(KnxChannelFan& channel, uint8_t _channelIndex /* this parameter is used in macros, do not rename */, uint8_t deviceType) override;
    virtual DoorWindowBridge* createDoorWindow(KnxChannelDoorWindow& channel, uint8_t _channelIndex /* this parameter is used in macros, do not rename */, uint8_t deviceType) override;
    virtual MediaBridge* createMedia(KnxChannelMedia& channel, uint8_t _channelIndex /* this parameter is used in macros, do not rename */, uint8_t deviceType) override;
    virtual LockBridge* createLock(KnxChannelLock& channel, uint8_t _channelIndex /* this parameter is used in macros, do not rename */, uint8_t deviceType) override;

    virtual const std::string name() override;
    virtual void initialize(SmartHomeBridgeModule* bridge) override;
    virtual void start(SmartHomeBridgeModule* bridge) override;
    virtual void loop() override;
    virtual void registerWebPages() override;

    // Any task: the state of the channel is sent with the next update
    void markChanged(uint8_t channelIndex);

    // For the page stream, which may run outside the loop task: only data fixed after start()
    bool ready() const { return _ready; }
    uint32_t bootId() const { return _bootId; }
    uint16_t channelCount() const { return _channelCount; }
    KnxChannelBase* channel(uint16_t channelIndex) const;
    WebVisuWidgetBase* widget(uint16_t channelIndex) const;

  private:
    static constexpr uint16_t MAX_CHANNELS = 256; // channel index is uint8_t
    static constexpr uint8_t RX_SLOTS = 8;
    static constexpr uint8_t RX_SLOT_SIZE = 8;

    struct RxSlot
    {
        uint8_t len;
        uint8_t data[RX_SLOT_SIZE];
    };

    SmartHomeBridgeModule* _bridge = nullptr;
    WebVisuWidgetBase** _widgets = nullptr; // HS_CALLOC, one entry per channel
    uint16_t _channelCount = 0;
    std::atomic<bool> _ready{false};
    uint32_t _bootId = 0;
    MainFunctionChangedHandler _changedHandler; // one handler shared by all channels

    // Changed channels, one bit each; set from any task, sent by loop()
    std::atomic<uint32_t> _pending[MAX_CHANNELS / 32] = {};
    std::atomic<bool> _anyPending{false};

    // Subscription: a visu page sends hello on connect and a keep-alive every 20 s
    std::atomic<bool> _helloRequested{false};
    std::atomic<bool> _keepAliveSeen{false};
    bool _subscribed = false;
    bool _helloPending = false;
    uint32_t _subscribedAt = 0;

    // Commands from the network callback (RP2040: ethernet IRQ), run in loop(); single producer, single consumer
    RxSlot _rx[RX_SLOTS] = {};
    volatile uint8_t _rxHead = 0;
    volatile uint8_t _rxTail = 0;

    uint8_t* _txBuffer = nullptr; // HS_MALLOC, one state message
    size_t _txCapacity = 0;

    template <class TWidget, class TChannel>
    TWidget* addWidget(TChannel& channel, uint8_t channelIndex);

    void receive(const char* data, size_t len);
    void processCommands();
    void runCommand(const uint8_t* data, size_t len);
    void markAll();
    bool takePending(uint8_t channelIndex);
    bool sendHello();
    void sendUpdates();
    bool flush(size_t used);
    size_t encodeRecord(uint8_t channelIndex, uint8_t* buf, size_t maxLen);
};

#endif

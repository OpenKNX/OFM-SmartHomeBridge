#pragma once
#ifndef SMARTHOMEBRIDGE_DEVICESONLY

#include <cstddef>
#include <cstdint>

class WebVisuBridge;
class KnxChannelBase;

// Binary protocol of the web visualisation, see doc/WebVisu.md.
// Must match web/assets/visu.js.
namespace WebVisuProtocol
{
    // Device kinds, sent once per device in the page
    enum Kind : uint8_t
    {
        KindGeneric = 0,
        KindSwitch = 1,
        KindDimmer = 2,
        KindRGB = 3,
        KindScene = 4,
        KindRolladen = 5,
        KindJalousie = 6,
        KindThermostat = 7,
        KindDisplay = 8,
        KindAlarm = 9,
        KindFan = 10,
        KindDoorWindow = 11,
        KindMedia = 12,
        KindLock = 13
    };

    // Device -> browser, first byte after "visu:"
    enum ServerMessage : uint8_t
    {
        MsgState = 1, // [count] then count records: [ch][flags][imgLen][img][valLen][val][extLen][ext]
        MsgHello = 2  // [bootId u32 LE][channel count u8]: answer to ClientHello
    };

    // Flags of a state record
    enum StateFlag : uint8_t
    {
        FlagOn = 0x01,
        FlagRecolor = 0x02,
        FlagClick = 0x04
    };

    // Browser -> device, first byte after "visu:"
    enum ClientMessage : uint8_t
    {
        ClientHello = 1,    // subscribe and request the full state
        ClientCommand = 2,  // [ch][op][args]
        ClientKeepAlive = 3 // stay subscribed, every 20 s
    };

    enum Op : uint8_t
    {
        OpClick = 1,     // main function
        OpPower = 2,     // [0/1]
        OpLevel = 3,     // [0..100] brightness, position, volume
        OpSlat = 4,      // [0..100]
        OpRGB = 5,       // [r][g][b]
        OpTarget = 6,    // [int16 LE] target temperature in 0.1 degree
        OpMode = 7,      // [mode]
        OpAutomatic = 8, // [0/1]
        OpActivate = 9,  // scene
        OpPlay = 10,     // [0/1]
        OpNext = 11,
        OpPrevious = 12,
        OpLock = 13 // [0/1]
    };
} // namespace WebVisuProtocol

// Base of the per-channel web visualisation devices. Holds the kind specific state,
// the generic part (value text, image, main state) comes from the channel itself.
class WebVisuWidgetBase
{
  public:
    explicit WebVisuWidgetBase(WebVisuBridge* webVisuBridge) : _webVisuBridge(webVisuBridge) {}
    virtual ~WebVisuWidgetBase() = default;

    virtual uint8_t webVisuKind() const = 0;
    // Kind specific state bytes ("ext" of the state record); returns the number of bytes written
    virtual size_t webVisuEncodeState(uint8_t* buf, size_t maxLen) const { return 0; }
    // Kind specific commands; OpClick is handled by the bridge for every kind
    virtual bool webVisuCommand(uint8_t op, const uint8_t* args, size_t len) { return false; }

  protected:
    // Marks the channel for the next state broadcast
    void webVisuChanged(KnxChannelBase* channel);
    static uint8_t clampPercent(int value) { return value < 0 ? 0 : (value > 100 ? 100 : (uint8_t)value); }

    WebVisuBridge* _webVisuBridge;
};

#endif

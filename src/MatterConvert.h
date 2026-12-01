#pragma once
// Conversions between KNX values and Matter attribute values.
// Pure functions without Arduino/SDK dependency: tested on the host (test/native).
#include <stdint.h>

namespace MatterConvert
{
    // Matter LevelControl CurrentLevel for lighting: 1..254 (0 is below MinLevel, 255 is null)
    constexpr uint8_t LevelMin = 1;
    constexpr uint8_t LevelMax = 254;

    // KNX brightness 0..100 % (DPT 5.001) -> CurrentLevel 1..254. 0 % gives the minimum level,
    // "off" is the OnOff attribute and not the level.
    inline uint8_t percentToLevel(uint8_t percent)
    {
        if (percent >= 100)
            return LevelMax;
        if (percent == 0)
            return LevelMin;
        // round to nearest, 1 % -> 3, 50 % -> 127
        uint16_t level = (uint16_t)((percent * (uint32_t)LevelMax + 50) / 100);
        return level < LevelMin ? LevelMin : (uint8_t)level;
    }

    // CurrentLevel 1..254 -> KNX brightness 1..100 %. A switched-on light has never 0 %.
    inline uint8_t levelToPercent(uint8_t level)
    {
        if (level >= LevelMax)
            return 100;
        if (level <= LevelMin)
            return 1;
        uint16_t percent = (uint16_t)((level * 100u + LevelMax / 2) / LevelMax);
        if (percent < 1)
            return 1;
        return percent > 100 ? 100 : (uint8_t)percent;
    }

    // Dimmer: what to send to KNX after the Matter state (OnOff, CurrentLevel) settled.
    // Matter commands change OnOff and CurrentLevel in several steps (e.g. "On" of a light with the lighting feature
    // sets the level to MinLevel and ramps it back to the stored level in the next timer tick), the bridge waits
    // until the attributes are stable and decides from the final state.
    enum class DimmerAction
    {
        None,       // nothing to send
        Off,        // switch off
        On,         // switch on with the switch-on behaviour of the ETS configuration
        Brightness  // set brightness (percent)
    };
    struct DimmerDecision
    {
        DimmerAction action;
        uint8_t brightness;
    };
    // on, level:          settled Matter state
    // levelBefore:        level before the change (last KNX state or last processed Matter state)
    // currentBrightness:  brightness of the channel in % (0 = off)
    inline DimmerDecision dimmerDecision(bool on, uint8_t level, uint8_t levelBefore, uint8_t currentBrightness)
    {
        if (!on)
            return {currentBrightness > 0 ? DimmerAction::Off : DimmerAction::None, 0};
        uint8_t percent = levelToPercent(level);
        if (currentBrightness == 0)
        {
            // "On" restores the stored level: switch-on behaviour of the ETS. A new level is MoveToLevelWithOnOff.
            if (level == levelBefore)
                return {DimmerAction::On, 0};
            return {DimmerAction::Brightness, percent};
        }
        if (percent != currentBrightness)
            return {DimmerAction::Brightness, percent};
        return {DimmerAction::None, 0};
    }

    // Matter Setup passcode rules (Matter Core spec 5.1.7.1): 1..99999998, not 11111111 .. 99999999, 12345678, 87654321
    inline bool isValidPasscode(uint32_t passcode)
    {
        if (passcode == 0 || passcode > 99999998)
            return false;
        if (passcode % 11111111 == 0)
            return false;
        if (passcode == 12345678 || passcode == 87654321)
            return false;
        return true;
    }

    // Maps a random 32 bit number to a valid passcode
    inline uint32_t passcodeFromRandom(uint32_t random)
    {
        uint32_t passcode = random % 99999998u + 1u;
        while (!isValidPasscode(passcode))
            passcode = passcode % 99999998u + 1u;
        return passcode;
    }

    // Discriminator: 12 bit
    inline uint16_t discriminatorFromRandom(uint32_t random)
    {
        return (uint16_t)(random & 0x0FFF);
    }
}

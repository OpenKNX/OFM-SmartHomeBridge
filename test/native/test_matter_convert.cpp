// Host tests of src/MatterConvert.h (KNX <-> Matter conversions of the Matter bridge)
#include "mini_test.h"
#include "MatterConvert.h"

using namespace MatterConvert;

TEST(percent_to_level_limits)
{
    CHECK_EQ(percentToLevel(0), 1);     // 0 % is "off" in OnOff, the level never goes below MinLevel
    CHECK_EQ(percentToLevel(1), 3);
    CHECK_EQ(percentToLevel(50), 127);
    CHECK_EQ(percentToLevel(99), 251);
    CHECK_EQ(percentToLevel(100), 254);
    CHECK_EQ(percentToLevel(255), 254); // out of range is clamped
}

TEST(level_to_percent_limits)
{
    CHECK_EQ(levelToPercent(0), 1);     // below MinLevel: switched on lights are never 0 %
    CHECK_EQ(levelToPercent(1), 1);
    CHECK_EQ(levelToPercent(2), 1);
    CHECK_EQ(levelToPercent(127), 50);
    CHECK_EQ(levelToPercent(253), 100);
    CHECK_EQ(levelToPercent(254), 100);
    CHECK_EQ(levelToPercent(255), 100); // null value is filtered before, clamped here
}

TEST(percent_level_roundtrip)
{
    // every KNX value 1..100 % comes back unchanged after Matter -> KNX
    for (int p = 1; p <= 100; p++)
        CHECK_EQ(levelToPercent(percentToLevel((uint8_t)p)), p);
}

TEST(level_percent_monotonic)
{
    uint8_t last = 0;
    for (int l = 1; l <= 254; l++)
    {
        uint8_t p = levelToPercent((uint8_t)l);
        CHECK(p >= last);
        CHECK(p >= 1 && p <= 100);
        last = p;
    }
}

// dimmerDecision(on, level, levelBefore, currentBrightness): decision from the settled Matter state

TEST(dimmer_off)
{
    // Off command: OnOff false, level restored to the stored level (LevelControl lighting)
    DimmerDecision d = dimmerDecision(false, 127, 127, 50);
    CHECK(d.action == DimmerAction::Off);
}

TEST(dimmer_off_while_off)
{
    CHECK(dimmerDecision(false, 127, 127, 0).action == DimmerAction::None);
}

TEST(dimmer_on_command_uses_ets_behaviour)
{
    // On command: level goes to MinLevel and back to the stored level -> settled level == level before
    DimmerDecision d = dimmerDecision(true, 200, 200, 0);
    CHECK(d.action == DimmerAction::On);
}

TEST(dimmer_move_to_level_with_on_off)
{
    // MoveToLevelWithOnOff while off: new level -> one brightness command, not On + Brightness
    DimmerDecision d = dimmerDecision(true, 127, 254, 0);
    CHECK(d.action == DimmerAction::Brightness);
    CHECK_EQ(d.brightness, 50);
}

TEST(dimmer_level_while_on)
{
    DimmerDecision d = dimmerDecision(true, 254, 76, 30);
    CHECK(d.action == DimmerAction::Brightness);
    CHECK_EQ(d.brightness, 100);
}

TEST(dimmer_same_brightness_no_telegram)
{
    // level 128 and 127 are both 50 %: no telegram
    CHECK(dimmerDecision(true, 128, 127, 50).action == DimmerAction::None);
}

TEST(dimmer_level_while_off_keeps_off)
{
    // MoveToLevel (without OnOff) while off changes only the stored level
    CHECK(dimmerDecision(false, 127, 254, 0).action == DimmerAction::None);
}

TEST(dimmer_knx_feedback_keeps_level)
{
    // KNX feedback 50 % after Matter set level 128: levelToPercent(128) == 50, the bridge keeps level 128
    CHECK_EQ(levelToPercent(128), 50);
    CHECK_EQ(levelToPercent(percentToLevel(50)), 50);
}

TEST(passcode_rules)
{
    CHECK(!isValidPasscode(0));
    CHECK(!isValidPasscode(11111111));
    CHECK(!isValidPasscode(22222222));
    CHECK(!isValidPasscode(88888888));
    CHECK(!isValidPasscode(99999999));
    CHECK(!isValidPasscode(12345678));
    CHECK(!isValidPasscode(87654321));
    CHECK(!isValidPasscode(100000000));
    CHECK(isValidPasscode(1));
    CHECK(isValidPasscode(20202021));
    CHECK(isValidPasscode(99999998));
}

TEST(passcode_from_random_always_valid)
{
    const uint32_t samples[] = {0u, 1u, 11111110u, 11111111u, 12345677u, 87654320u, 99999997u, 99999998u,
                                0xFFFFFFFFu, 0x80000000u, 1234567890u};
    for (uint32_t r : samples)
        CHECK(isValidPasscode(passcodeFromRandom(r)));
    uint32_t x = 2463534242u; // xorshift sweep
    for (int i = 0; i < 100000; i++)
    {
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        CHECK(isValidPasscode(passcodeFromRandom(x)));
    }
}

TEST(discriminator_12_bit)
{
    CHECK_EQ(discriminatorFromRandom(0xFFFFFFFFu), 0x0FFF);
    CHECK_EQ(discriminatorFromRandom(0x12345678u), 0x0678);
}

int main()
{
    return mini::run();
}

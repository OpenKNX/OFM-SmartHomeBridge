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

// ---- Window Covering

TEST(blinds_percent100ths)
{
    CHECK_EQ(blindsToPercent100ths(0), 0);       // KNX 0 % = open = Matter 0
    CHECK_EQ(blindsToPercent100ths(100), 10000); // closed
    CHECK_EQ(blindsToPercent100ths(37), 3700);
    CHECK_EQ(blindsToPercent100ths(200), 10000);
    CHECK_EQ(percent100thsToBlinds(0), 0);
    CHECK_EQ(percent100thsToBlinds(49), 0);
    CHECK_EQ(percent100thsToBlinds(50), 1);
    CHECK_EQ(percent100thsToBlinds(3749), 37);
    CHECK_EQ(percent100thsToBlinds(10000), 100);
    CHECK_EQ(percent100thsToBlinds(0xFFFF), 100);
    for (int p = 0; p <= 100; p++)
        CHECK_EQ(percent100thsToBlinds(blindsToPercent100ths((uint8_t)p)), p);
}

TEST(door_window_percent100ths_inverted)
{
    CHECK_EQ(doorWindowToPercent100ths(100), 0);   // KNX 100 % = open = Matter 0
    CHECK_EQ(doorWindowToPercent100ths(0), 10000); // closed
    CHECK_EQ(doorWindowToPercent100ths(30), 7000);
    CHECK_EQ(percent100thsToDoorWindow(0), 100);
    CHECK_EQ(percent100thsToDoorWindow(10000), 0);
    for (int p = 0; p <= 100; p++)
        CHECK_EQ(percent100thsToDoorWindow(doorWindowToPercent100ths((uint8_t)p)), p);
}

TEST(operational_status)
{
    CHECK_EQ(operationalStatus(false, false, true), 0);
    CHECK_EQ(operationalStatus(true, false, false), 0x05);  // global + lift opening
    CHECK_EQ(operationalStatus(false, true, false), 0x0A);  // closing
    CHECK_EQ(operationalStatus(false, true, true), 0x2A);   // with tilt
}

// ---- Measurements

TEST(temperature)
{
    int16_t v = 0;
    CHECK(celsiusToMatter(21.5, v));
    CHECK_EQ(v, 2150);
    CHECK(celsiusToMatter(-10.25, v));
    CHECK_EQ(v, -1025);
    CHECK(celsiusToMatter(0.004, v));
    CHECK_EQ(v, 0);
    CHECK(celsiusToMatter(327.67, v));
    CHECK_EQ(v, 32767);
    CHECK(!celsiusToMatter(400, v));
    CHECK(!celsiusToMatter(-300, v));
    CHECK(!celsiusToMatter(NAN, v));
    CHECK(matterToCelsius(2150) == 21.5);
}

TEST(humidity)
{
    uint16_t v = 0;
    CHECK(humidityToMatter(45.5, v));
    CHECK_EQ(v, 4550);
    CHECK(humidityToMatter(0, v));
    CHECK_EQ(v, 0);
    CHECK(humidityToMatter(100, v));
    CHECK_EQ(v, 10000);
    CHECK(!humidityToMatter(101, v));
    CHECK(!humidityToMatter(-1, v));
}

TEST(lux_log_scale)
{
    uint16_t v = 0;
    CHECK(luxToMatter(0, v));
    CHECK_EQ(v, 0);        // too low to measure
    CHECK(luxToMatter(1, v));
    CHECK_EQ(v, 1);
    CHECK(luxToMatter(0.5, v));
    CHECK_EQ(v, 1);        // below 1 lux: smallest value
    CHECK(luxToMatter(10, v));
    CHECK_EQ(v, 10001);
    CHECK(luxToMatter(1000, v));
    CHECK_EQ(v, 30001);
    CHECK(luxToMatter(100000, v));
    CHECK_EQ(v, 50001);
    CHECK(luxToMatter(1e9, v));
    CHECK_EQ(v, 0xFFFE);   // clamped
    CHECK(!luxToMatter(-1, v));
}

// ---- Thermostat

TEST(thermostat_modes)
{
    CHECK_EQ(knxModeToSystemMode(0), 0);
    CHECK_EQ(knxModeToSystemMode(1), 4);
    CHECK_EQ(knxModeToSystemMode(2), 3);
    CHECK_EQ(knxModeToSystemMode(3), 1);
    uint8_t m = 99;
    for (uint8_t knx = 0; knx <= 3; knx++)
    {
        CHECK(systemModeToKnxMode(knxModeToSystemMode(knx), m));
        CHECK_EQ(m, knx);
    }
    CHECK(systemModeToKnxMode(5, m));
    CHECK_EQ(m, 1);                  // emergency heat -> heating
    CHECK(!systemModeToKnxMode(7, m)); // fan only
    CHECK_EQ(runningState(0), 0);
    CHECK_EQ(runningState(1), 1);
    CHECK_EQ(runningState(2), 2);
    CHECK_EQ(controlSequence(true, false), 2);
    CHECK_EQ(controlSequence(false, true), 0);
    CHECK_EQ(controlSequence(true, true), 4);
}

// ---- Lock

TEST(lock_state)
{
    CHECK_EQ(lockState(true, false), 1);
    CHECK_EQ(lockState(false, false), 2);
    CHECK_EQ(lockState(true, true), 0);
    CHECK_EQ(lockState(false, true), 0);
}

// ---- Color

static bool near(int a, int b, int tolerance)
{
    return a - b <= tolerance && b - a <= tolerance;
}

TEST(color_primaries_hs)
{
    Rgb red = hsToRgb(0, 254);
    CHECK(red.r == 255 && red.g == 0 && red.b == 0);
    Rgb green = hsToRgb(85, 254); // 120°: 120 * 254 / 360 = 84.7
    CHECK(green.g == 255 && green.r <= 3 && green.b <= 3);
    Rgb blue = hsToRgb(169, 254); // 240°
    CHECK(blue.b == 255 && blue.g <= 3 && blue.r <= 3);
    Rgb white = hsToRgb(123, 0);
    CHECK(white.r == 255 && white.g == 255 && white.b == 255);
    Rgb top = hsToRgb(254, 254); // 360° = red
    CHECK(top.r == 255 && top.g == 0 && top.b <= 1);
}

TEST(color_rgb_to_hsv)
{
    Hsv h = rgbToHsv({255, 0, 0});
    CHECK_EQ(h.hue, 0);
    CHECK_EQ(h.saturation, 254);
    CHECK_EQ(h.level, 254);
    h = rgbToHsv({0, 0, 128});
    CHECK_EQ(h.hue, 169);
    CHECK_EQ(h.saturation, 254);
    CHECK_EQ(h.level, 127);
    h = rgbToHsv({255, 255, 255});
    CHECK_EQ(h.saturation, 0);
    CHECK_EQ(h.level, 254);
    h = rgbToHsv({0, 0, 0});
    CHECK_EQ(h.level, 1);
    h = rgbToHsv({255, 0, 1}); // just below 360°
    CHECK(h.hue == 0 || h.hue == 253);
}

TEST(color_rgb_roundtrip_hs)
{
    // KNX RGB -> HS + level -> RGB: each channel within 3 (hue has 254 steps)
    const uint32_t samples[] = {0xFF0000, 0x00FF00, 0x0000FF, 0xFFFFFF, 0xFF8000, 0x123456, 0x808080, 0x00FFFF, 0x7F007F, 0x010203};
    for (uint32_t v : samples)
    {
        Rgb c = knxToRgb(v);
        Hsv h = rgbToHsv(c);
        Rgb back = scaleRgb(hsToRgb(h.hue, h.saturation), h.level);
        CHECK(near(back.r, c.r, 3));
        CHECK(near(back.g, c.g, 3));
        CHECK(near(back.b, c.b, 3));
    }
}

TEST(color_xy)
{
    uint16_t x, y;
    rgbToXy({255, 255, 255}, x, y);
    CHECK(near(x, 20493, 100)); // D65 0.3127
    CHECK(near(y, 21561, 100)); // 0.3290
    Rgb w = xyToRgb(x, y);
    CHECK(w.r >= 250 && w.g >= 250 && w.b >= 250);
    rgbToXy({255, 0, 0}, x, y);
    Rgb r = xyToRgb(x, y);
    CHECK(r.r == 255 && r.g <= 5 && r.b <= 5);
    rgbToXy({0, 0, 255}, x, y);
    Rgb b = xyToRgb(x, y);
    CHECK(b.b == 255 && b.r <= 5 && b.g <= 5);
    rgbToXy({0, 0, 0}, x, y); // black: white point
    CHECK(x > 0 && y > 0);
}

TEST(color_temperature)
{
    Rgb warm = miredsToRgb(370); // 2700 K
    CHECK(warm.r == 255 && warm.g > 150 && warm.g < 190 && warm.b < 120);
    Rgb neutral = miredsToRgb(153); // 6500 K
    CHECK(neutral.r > 245 && neutral.g > 240 && neutral.b > 240);
    Rgb cold = miredsToRgb(100); // 10000 K
    CHECK(cold.b == 255 && cold.r < 220);
    Rgb zero = miredsToRgb(0);
    CHECK(zero.b == 255);
}

TEST(color_mode_dispatch)
{
    Rgb hs = matterColorToRgb(0, 0, 254, 0, 0, 0);
    CHECK(hs.r == 255 && hs.g == 0);
    Rgb ct = matterColorToRgb(2, 0, 0, 0, 0, 370);
    CHECK(ct.r == 255 && ct.b < 120);
    CHECK_EQ(rgbToKnx({0x12, 0x34, 0x56}), 0x123456u);
    Rgb half = scaleRgb({255, 100, 0}, 127);
    CHECK(half.r == 128 && half.g == 50 && half.b == 0);
}

int main()
{
    return mini::run();
}

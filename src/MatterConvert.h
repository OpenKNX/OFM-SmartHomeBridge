#pragma once
// Conversions between KNX values and Matter attribute values.
// Pure functions without Arduino/SDK dependency: tested on the host (test/native).
#include <stdint.h>
#include <math.h>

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

    // ---------------------------------------------------------------------------------------------------------------
    // Window Covering (Percent100ths: 0 = open, 10000 = closed)
    // ---------------------------------------------------------------------------------------------------------------

    // Blinds (Rolladen, Markise, Jalousie): KNX position 0 % = open, 100 % = closed, same direction as Matter
    inline uint16_t blindsToPercent100ths(uint8_t percent)
    {
        return (uint16_t)((percent > 100 ? 100 : percent) * 100u);
    }
    inline uint8_t percent100thsToBlinds(uint16_t value)
    {
        if (value >= 10000)
            return 100;
        return (uint8_t)((value + 50u) / 100u);
    }
    // Window / door / garage door (KnxChannelDoorWindow): KNX position 100 % = open, 0 % = closed, inverted
    inline uint16_t doorWindowToPercent100ths(uint8_t percent)
    {
        return (uint16_t)((100u - (percent > 100 ? 100 : percent)) * 100u);
    }
    inline uint8_t percent100thsToDoorWindow(uint16_t value)
    {
        return (uint8_t)(100u - percent100thsToBlinds(value));
    }
    // OperationalStatus bitmap: global (bits 0-1) and lift (bits 2-3), 1 = opening, 2 = closing
    inline uint8_t operationalStatus(bool opening, bool closing, bool tilt)
    {
        uint8_t state = opening ? 1 : (closing ? 2 : 0);
        return (uint8_t)(state | (state << 2) | (tilt ? (state << 4) : 0));
    }

    // ---------------------------------------------------------------------------------------------------------------
    // Measurements (false = invalid value, the attribute is set to null)
    // ---------------------------------------------------------------------------------------------------------------

    // °C -> 0.01 °C, range of the Matter TemperatureMeasurement / Thermostat (-273.15 .. 327.67 °C)
    inline bool celsiusToMatter(double celsius, int16_t& value)
    {
        if (isnan(celsius) || celsius < -273.15 || celsius > 327.67)
            return false;
        value = (int16_t)lround(celsius * 100.0);
        return true;
    }
    inline double matterToCelsius(int16_t value)
    {
        return value / 100.0;
    }
    // % -> 0.01 %, 0..10000
    inline bool humidityToMatter(double percent, uint16_t& value)
    {
        if (isnan(percent) || percent < 0 || percent > 100)
            return false;
        value = (uint16_t)lround(percent * 100.0);
        return true;
    }
    // lux -> 10000 * log10(lux) + 1 (IlluminanceMeasurement), 0 = too low to measure, max 0xFFFE
    inline bool luxToMatter(double lux, uint16_t& value)
    {
        if (isnan(lux) || lux < 0)
            return false;
        if (lux == 0)
        {
            value = 0;
            return true;
        }
        double v = 10000.0 * log10(lux) + 1.0;
        if (v < 1)
            v = 1;
        if (v > 0xFFFE)
            v = 0xFFFE;
        value = (uint16_t)lround(v);
        return true;
    }

    // ---------------------------------------------------------------------------------------------------------------
    // Thermostat. KNX modes (ThermostatMode): 0 off, 1 heating, 2 cooling, 3 auto.
    // Matter SystemMode: 0 off, 1 auto, 3 cool, 4 heat (5 emergency heat, 7 fan only, ...)
    // ---------------------------------------------------------------------------------------------------------------
    inline uint8_t knxModeToSystemMode(uint8_t mode)
    {
        switch (mode)
        {
        case 1: return 4;
        case 2: return 3;
        case 3: return 1;
        default: return 0;
        }
    }
    // false: no KNX mode for this SystemMode
    inline bool systemModeToKnxMode(uint8_t systemMode, uint8_t& mode)
    {
        switch (systemMode)
        {
        case 0: mode = 0; return true;
        case 1: mode = 3; return true;
        case 3: mode = 2; return true;
        case 4:
        case 5: mode = 1; return true; // emergency heat = heat
        default: return false;
        }
    }
    // KNX current state (ThermostatCurrentState: 0 off, 1 heating, 2 cooling) -> ThermostatRunningState bitmap
    inline uint16_t runningState(uint8_t currentState)
    {
        return currentState == 1 ? 0x0001 : (currentState == 2 ? 0x0002 : 0);
    }
    // ControlSequenceOfOperation from the KNX heating / cooling configuration
    inline uint8_t controlSequence(bool heating, bool cooling)
    {
        if (heating && cooling)
            return 4; // cooling and heating
        return cooling ? 0 : 2; // cooling only : heating only
    }

    // ---------------------------------------------------------------------------------------------------------------
    // Door lock: LockState 0 not fully locked, 1 locked, 2 unlocked
    // ---------------------------------------------------------------------------------------------------------------
    inline uint8_t lockState(bool locked, bool blocked)
    {
        if (blocked)
            return 0;
        return locked ? 1 : 2;
    }

    // ---------------------------------------------------------------------------------------------------------------
    // Color (KNX RGB 0xRRGGBB, DPT 232.600 <-> Matter ColorControl)
    // Matter: CurrentHue / CurrentSaturation 0..254, CurrentX / CurrentY 0..65279 (CIE 1931 x/y * 65536),
    // ColorTemperatureMireds, CurrentLevel 1..254 (brightness)
    // ---------------------------------------------------------------------------------------------------------------
    struct Rgb
    {
        uint8_t r, g, b;
    };
    inline uint32_t rgbToKnx(Rgb c)
    {
        return ((uint32_t)c.r << 16) | ((uint32_t)c.g << 8) | c.b;
    }
    inline Rgb knxToRgb(uint32_t v)
    {
        return {(uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v};
    }
    inline uint8_t clampByte(double v)
    {
        if (!(v > 0))
            return 0;
        return v >= 255 ? 255 : (uint8_t)lround(v);
    }
    // RGB scaled with the Matter level (level 254 = unchanged)
    inline Rgb scaleRgb(Rgb c, uint8_t level)
    {
        double f = (level >= LevelMax ? LevelMax : level) / (double)LevelMax;
        return {clampByte(c.r * f), clampByte(c.g * f), clampByte(c.b * f)};
    }
    // Hue / saturation (0..254) at full brightness -> RGB
    inline Rgb hsToRgb(uint8_t hue, uint8_t saturation)
    {
        double h = (hue > 254 ? 254 : hue) * 360.0 / 254.0; // hue in degrees = CurrentHue * 360 / 254
        double s = (saturation > 254 ? 254 : saturation) / 254.0;
        double c = s; // value 1
        double hp = h / 60.0;
        double x = c * (1 - fabs(fmod(hp, 2.0) - 1));
        double r = 0, g = 0, b = 0;
        if (hp >= 6) hp = 0;
        if (hp < 1) { r = c; g = x; }
        else if (hp < 2) { r = x; g = c; }
        else if (hp < 3) { g = c; b = x; }
        else if (hp < 4) { g = x; b = c; }
        else if (hp < 5) { r = x; b = c; }
        else { r = c; b = x; }
        double m = 1 - c;
        return {clampByte((r + m) * 255), clampByte((g + m) * 255), clampByte((b + m) * 255)};
    }
    struct Hsv
    {
        uint8_t hue;        // 0..254
        uint8_t saturation; // 0..254
        uint8_t level;      // 1..254 (brightness = max channel)
    };
    inline Hsv rgbToHsv(Rgb c)
    {
        uint8_t max = c.r > c.g ? (c.r > c.b ? c.r : c.b) : (c.g > c.b ? c.g : c.b);
        uint8_t min = c.r < c.g ? (c.r < c.b ? c.r : c.b) : (c.g < c.b ? c.g : c.b);
        Hsv out;
        long level = lround(max * (double)LevelMax / 255.0);
        out.level = (uint8_t)(level < LevelMin ? LevelMin : level);
        if (max == 0 || max == min)
        {
            out.hue = 0;
            out.saturation = 0;
            return out;
        }
        double d = max - min;
        double h;
        if (max == c.r)
            h = 60.0 * fmod((c.g - c.b) / d, 6.0);
        else if (max == c.g)
            h = 60.0 * ((c.b - c.r) / d + 2.0);
        else
            h = 60.0 * ((c.r - c.g) / d + 4.0);
        if (h < 0)
            h += 360.0;
        long hue = lround(h * 254.0 / 360.0);
        out.hue = (uint8_t)(hue >= 254 ? 0 : hue); // 360° = 0°
        out.saturation = (uint8_t)lround(d / max * 254.0);
        return out;
    }
    inline double srgbGamma(double v)
    {
        return v <= 0.0031308 ? 12.92 * v : 1.055 * pow(v, 1.0 / 2.4) - 0.055;
    }
    inline double srgbLinear(double v)
    {
        return v <= 0.04045 ? v / 12.92 : pow((v + 0.055) / 1.055, 2.4);
    }
    // CIE x/y (Matter 0..65279 = 0..0.996) at full brightness -> RGB (sRGB, normalized to the largest channel)
    inline Rgb xyToRgb(uint16_t currentX, uint16_t currentY)
    {
        double x = currentX / 65536.0;
        double y = currentY / 65536.0;
        if (y < 0.0001)
            y = 0.0001;
        double Y = 1.0;
        double X = x * Y / y;
        double Z = (1.0 - x - y) * Y / y;
        double r = 3.2406 * X - 1.5372 * Y - 0.4986 * Z;
        double g = -0.9689 * X + 1.8758 * Y + 0.0415 * Z;
        double b = 0.0557 * X - 0.2040 * Y + 1.0570 * Z;
        if (r < 0) r = 0;
        if (g < 0) g = 0;
        if (b < 0) b = 0;
        double m = r > g ? (r > b ? r : b) : (g > b ? g : b);
        if (m <= 0)
            return {255, 255, 255};
        r = srgbGamma(r / m);
        g = srgbGamma(g / m);
        b = srgbGamma(b / m);
        return {clampByte(r * 255), clampByte(g * 255), clampByte(b * 255)};
    }
    inline void rgbToXy(Rgb c, uint16_t& currentX, uint16_t& currentY)
    {
        double r = srgbLinear(c.r / 255.0), g = srgbLinear(c.g / 255.0), b = srgbLinear(c.b / 255.0);
        double X = 0.4124 * r + 0.3576 * g + 0.1805 * b;
        double Y = 0.2126 * r + 0.7152 * g + 0.0722 * b;
        double Z = 0.0193 * r + 0.1192 * g + 0.9505 * b;
        double sum = X + Y + Z;
        if (sum <= 0)
        {
            currentX = 0x5000; // D65 white point 0.3127 / 0.3290
            currentY = 0x5439;
            return;
        }
        double x = X / sum * 65536.0, y = Y / sum * 65536.0;
        currentX = (uint16_t)(x > 65279 ? 65279 : lround(x));
        currentY = (uint16_t)(y > 65279 ? 65279 : lround(y));
    }
    // Color temperature (mireds) -> RGB at full brightness (approximation of the Planckian locus, 1000..40000 K)
    inline Rgb miredsToRgb(uint16_t mireds)
    {
        if (mireds == 0)
            mireds = 1;
        double t = 1000000.0 / mireds / 100.0; // kelvin / 100
        if (t < 10) t = 10;
        if (t > 400) t = 400;
        double r, g, b;
        if (t <= 66)
        {
            r = 255;
            g = 99.4708025861 * log(t) - 161.1195681661;
            b = t <= 19 ? 0 : 138.5177312231 * log(t - 10) - 305.0447927307;
        }
        else
        {
            r = 329.698727446 * pow(t - 60, -0.1332047592);
            g = 288.1221695283 * pow(t - 60, -0.0755148492);
            b = 255;
        }
        return {clampByte(r), clampByte(g), clampByte(b)};
    }
    // Matter ColorMode: 0 hue/saturation, 1 x/y, 2 color temperature
    inline Rgb matterColorToRgb(uint8_t colorMode, uint8_t hue, uint8_t saturation, uint16_t x, uint16_t y, uint16_t mireds)
    {
        switch (colorMode)
        {
        case 1: return xyToRgb(x, y);
        case 2: return miredsToRgb(mireds);
        default: return hsToRgb(hue, saturation);
        }
    }
}

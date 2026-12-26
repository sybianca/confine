// SPDX-License-Identifier: AGPL-3.0-only
#include "ParamTable.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <locale>
#include <sstream>

namespace confine::params
{
namespace
{
constexpr std::string_view kInfinity = "\xE2\x88\x9E";
constexpr double kCubicExponent = 3.0; // Pre-delay: finer resolution at short times.

std::string format (const char* fmt, double v)
{
    std::array<char, 64> buf {};
    std::snprintf (buf.data(), buf.size(), fmt, v);
    std::string out (buf.data());
    std::replace (out.begin(), out.end(), ',', '.'); // printf follows the host's locale
    return out;
}

std::string lower (std::string_view s)
{
    std::string out (s);
    std::transform (out.begin(), out.end(), out.begin(), [] (unsigned char c) { return static_cast<char> (std::tolower (c)); });
    return out;
}

std::string trim (std::string s)
{
    const auto notSpace = [] (unsigned char c) { return ! std::isspace (c); };
    s.erase (s.begin(), std::find_if (s.begin(), s.end(), notSpace));
    s.erase (std::find_if (s.rbegin(), s.rend(), notSpace).base(), s.end());
    return s;
}

double clampTo (const Info& p, double v) { return std::clamp (v, p.min, p.max); }

// Splits "1,5 kHz" into 1.5 and "khz".
bool splitNumber (const std::string& text, double& number, std::string& unit)
{
    std::string t = text;
    std::replace (t.begin(), t.end(), ',', '.');

    // The number is cut out by hand and read in the classic locale: the host may have set one with a
    // decimal comma, and stream extraction on its own swallows the first letters of "dB".
    std::size_t end = 0;
    const auto isDigit = [&t] (std::size_t i) { return i < t.size() && std::isdigit (static_cast<unsigned char> (t[i])) != 0; };
    const auto skipSign = [&t, &end] { if (end < t.size() && (t[end] == '+' || t[end] == '-')) ++end; };
    const auto skipDigits = [&] { while (isDigit (end)) ++end; };
    skipSign();
    skipDigits();
    if (end < t.size() && t[end] == '.')
    {
        ++end;
        skipDigits();
    }
    if (end < t.size() && (t[end] == 'e' || t[end] == 'E'))
    {
        const std::size_t mantissa = end++;
        skipSign();
        if (isDigit (end))
            skipDigits();
        else
            end = mantissa;
    }

    std::istringstream stream (t.substr (0, end));
    stream.imbue (std::locale::classic());
    if (! (stream >> number) || ! std::isfinite (number))
        return false;
    unit = trim (t.substr (end));
    return true;
}
} // namespace

const Info* find (std::string_view id)
{
    for (const auto& p : kAll)
        if (p.id == id)
            return &p;
    return nullptr;
}

double toNormalized (const Info& p, double v)
{
    v = clampTo (p, v);
    switch (p.curve)
    {
        case Curve::Linear: return (v - p.min) / (p.max - p.min);
        case Curve::Log:    return std::log (v / p.min) / std::log (p.max / p.min);
        case Curve::Cubic:  return std::pow ((v - p.min) / (p.max - p.min), 1.0 / kCubicExponent);
    }
    return 0.0;
}

double fromNormalized (const Info& p, double n)
{
    n = std::clamp (n, 0.0, 1.0);
    switch (p.curve)
    {
        case Curve::Linear: return p.min + (p.max - p.min) * n;
        case Curve::Log:    return p.min * std::pow (p.max / p.min, n);
        case Curve::Cubic:  return p.min + (p.max - p.min) * std::pow (n, kCubicExponent);
    }
    return p.min;
}

std::string toText (const Info& p, double v)
{
    switch (p.format)
    {
        case Format::Milliseconds:
            return std::round (v) >= 1000.0 ? format ("%.2f s", v / 1000.0) : format ("%.0f ms", v);
        case Format::Shape:
            if (std::abs (v) < kShapeDirectBelow)
                return "Direct";
            return (v < 0 ? "Reverse " : "Bloom ") + format ("%.0f", std::abs (v));
        case Format::Percent:   return format ("%.0f %%", v);
        case Format::Decay:
            if (v >= kDecayInfiniteFromS)
                return std::string (kInfinity);
            return std::round (v * 10.0) / 10.0 < 10.0 ? format ("%.1f s", v) : format ("%.0f s", v);
        case Format::Hertz:     return format ("%.2f Hz", v);
        case Format::Cents:     return format ("%.0f cents", v);
        case Format::LowCut:
            if (v < kLowCutOffBelowHz)
                return "Off";
            return std::round (v) >= 1000.0 ? format ("%.1f kHz", v / 1000.0) : format ("%.0f Hz", v);
        case Format::HighCut:
            if (v > kHighCutOffAboveHz)
                return "Off";
            return std::round (v) >= 1000.0 ? format ("%.1f kHz", v / 1000.0) : format ("%.0f Hz", v);
        case Format::Decibels:  return (v > 0.05 ? "+" : "") + format ("%.1f dB", v);
        case Format::Sync:
        {
            const auto i = static_cast<std::size_t> (std::clamp (std::lround (v), 0L, static_cast<long> (kSyncNames.size()) - 1));
            return std::string (kSyncNames[i]);
        }
        case Format::Toggle:    return v >= 0.5 ? "Yes" : "No";
        case Format::DuckSource: return std::string (kDuckSourceNames[v >= 0.5 ? 1 : 0]);
    }
    return {};
}

std::optional<double> fromText (const Info& p, std::string_view input)
{
    const std::string text = lower (trim (std::string (input)));
    if (text.empty())
        return std::nullopt;

    const bool isOff = text == "off";
    const bool isInfinite = text == "inf" || text == "infinite" || text == "infinity" || text == kInfinity;

    switch (p.format)
    {
        case Format::Sync:
            for (std::size_t i = 0; i < kSyncNames.size(); ++i)
                if (lower (kSyncNames[i]) == text)
                    return static_cast<double> (i);
            return std::nullopt;

        case Format::DuckSource:
            for (std::size_t i = 0; i < kDuckSourceNames.size(); ++i)
                if (lower (kDuckSourceNames[i]) == text)
                    return static_cast<double> (i);
            return std::nullopt;

        case Format::Toggle:
            if (text == "yes" || text == "on" || text == "1" || text == "true")
                return 1.0;
            if (text == "no" || isOff || text == "0" || text == "false")
                return 0.0;
            return std::nullopt;

        case Format::Shape:
        {
            if (text == "direct")
                return 0.0;
            bool forceNegative = false, forcePositive = false;
            std::string rest = text;
            if (rest.rfind ("reverse", 0) == 0) { forceNegative = true; rest = trim (rest.substr (7)); }
            else if (rest.rfind ("bloom", 0) == 0) { forcePositive = true; rest = trim (rest.substr (5)); }
            double n = 0.0;
            std::string unit;
            if (! splitNumber (rest, n, unit) || ! unit.empty())
                return std::nullopt;
            if (forceNegative) n = -std::abs (n);
            if (forcePositive) n = std::abs (n);
            return clampTo (p, n);
        }

        default:
            break;
    }

    if (p.format == Format::Decay && isInfinite)
        return p.max;
    if (p.format == Format::LowCut && isOff)
        return p.min;
    if (p.format == Format::HighCut && isOff)
        return p.max;

    double n = 0.0;
    std::string unit;
    if (! splitNumber (text, n, unit))
        return std::nullopt;

    switch (p.format)
    {
        case Format::Milliseconds:
            if (unit.empty() || unit == "ms") return clampTo (p, n);
            if (unit == "s") return clampTo (p, n * 1000.0);
            return std::nullopt;
        case Format::Decay:
            if (unit.empty() || unit == "s") return clampTo (p, n);
            if (unit == "ms") return clampTo (p, n / 1000.0);
            return std::nullopt;
        case Format::Hertz:
        case Format::LowCut:
        case Format::HighCut:
            if (unit.empty() || unit == "hz") return clampTo (p, n);
            if (unit == "khz") return clampTo (p, n * 1000.0);
            return std::nullopt;
        case Format::Percent:
            if (unit.empty() || unit == "%") return clampTo (p, n);
            return std::nullopt;
        case Format::Cents:
            if (unit.empty() || unit == "cents" || unit == "cent" || unit == "ct") return clampTo (p, n);
            return std::nullopt;
        case Format::Decibels:
            if (unit.empty() || unit == "db") return clampTo (p, n);
            return std::nullopt;
        default:
            return std::nullopt;
    }
}

} // namespace confine::params

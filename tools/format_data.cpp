// Build with a host C++17 compiler and ICU4C 78.3 (-licui18n -licuuc).
#include <unicode/dtfmtsym.h>
#include <unicode/dcfmtsym.h>
#include <unicode/dtptngen.h>
#include <unicode/smpdtfmt.h>
#include <unicode/tznames.h>
#include <algorithm>
#include <array>
#include <cstdio>
#include <iostream>
#include <map>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <vector>

using namespace icu;
using namespace std;

namespace
{
UErrorCode status;
using Symbols            = DateFormatSymbols;
constexpr auto widths    = { Symbols::ABBREVIATED, Symbols::WIDE, Symbols::NARROW };
constexpr auto locales   = { "en", "en-GB", "de", "de-AT", "fr", "es", "it", "zh", "zh-TW", "ja",
                             "ko", "ar",    "fa", "he",    "hi", "th", "ru", "pt", "nl",    "sv" };
constexpr auto calendars = { "gregorian", "japanese", "buddhist", "roc",    "coptic",  "ethiopic",
                             "indian",    "persian",  "islamic",  "hebrew", "chinese", "dangi" };
vector<string> zones;
auto           utf8(const UnicodeString& s) {
    string out;
    s.toUTF8String(out);
    return out;
}

struct Pool {
    map<string, unsigned> index;
    vector<string>        entries;
    unsigned              add(string s) {
        auto [it, inserted] = index.emplace(s, entries.size());
        if (inserted) entries.push_back(std::move(s));
        return it->second;
    }
} strings, patterns, months, eras, zone_names, date_patterns;

unsigned text(const UnicodeString& s) {
    return strings.add(utf8(s));
}
void check() {
    if (U_FAILURE(status)) throw runtime_error(u_errorName(status));
}

void literal(ostream& out, const string& value) {
    out << '"';
    for (auto c : value) {
        if (c == '\\' || c == '"') out << '\\';
        if (c == '\n' || c == '\r') throw runtime_error("line break in CLDR string");
        out << c;
    }
    out << '"';
}

template<class T>
void list(ostream& out, const T& data) {
    out << "{";
    for (const auto& v : data) out << v << ",";
    out << "}";
}

struct PatternToken {
    char     field;
    unsigned value;
};
vector<PatternToken> tokens;
unsigned             compile_pattern(const UnicodeString& input) {
    auto raw = utf8(input);
    for (string separator : { "\u202f", "\u00a0" }) {
        for (auto at = raw.find(separator); at != string::npos; at = raw.find(separator))
            raw.replace(at, separator.size(), " ");
    }
    auto existing = patterns.index.find(raw);
    if (existing != patterns.index.end()) return existing->second;
    bool   quoted = false;
    string buf;
    auto   flush = [&] {
        if (! buf.empty()) {
            tokens.push_back({ ' ', strings.add(buf) });
            buf.clear();
        }
    };
    auto start = tokens.size();
    for (size_t i = 0; i < raw.size(); ++i) {
        auto c = raw[i];
        if (c == '\'') {
            if (i + 1 < raw.size() && raw[i + 1] == c) {
                ++i;
                buf += c;
            } else
                quoted = ! quoted;
        } else if (! quoted && ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'))) {
            flush();
            unsigned count = 1;
            while (i + 1 < raw.size() && raw[i + 1] == c) ++count, ++i;
            tokens.push_back({ c, count });
        } else
            buf += c;
    }
    flush();
    if (quoted) throw runtime_error("unmatched date pattern quote");
    auto id              = patterns.add(raw);
    patterns.entries[id] = "{" + to_string(start) + "," + to_string(tokens.size() - start) + "}";
    return id;
}

unsigned style(const string& locale, int index, bool time) {
    auto                   style = DateFormat::EStyle(index);
    unique_ptr<DateFormat> df(time ? DateFormat::createTimeInstance(style, locale.c_str())
                                   : DateFormat::createDateInstance(style, locale.c_str()));
    UnicodeString          value;
    return compile_pattern(dynamic_cast<SimpleDateFormat&>(*df).toPattern(value));
}

void calendars_for(ostream& out, string locale) {
    out << "{";
    for (string calendar : calendars) {
        auto             name = locale + "@calendar=" + calendar;
        SimpleDateFormat df(UnicodeString("MMM"), Locale(name.c_str()), status);
        check();
        auto    s = df.getDateFormatSymbols();
        int32_t size;
        out << "{{";
        for (auto context : { Symbols::FORMAT, Symbols::STANDALONE }) {
            out << "{";
            for (auto width : widths) {
                auto                names = s->getMonths(size, context, width);
                array<unsigned, 14> ids {};
                for (int i = 0; i < min(14, size); ++i) ids[i] = text(names[i]);
                ostringstream row;
                list(row, ids);
                out << months.add(row.str()) << ",";
            }
            out << "},";
        }
        out << "},{";
        for (auto width : widths) {
            auto               names = width == Symbols::ABBREVIATED ? s->getEras(size)
                                       : width == Symbols::WIDE      ? s->getEraNames(size)
                                                                     : s->getNarrowEras(size);
            array<unsigned, 5> ids {};
            int                first = max(0, size - 5);
            for (int i = first; i < size; ++i) ids[i - first] = text(names[i]);
            ostringstream row;
            list(row, ids);
            out << eras.add(row.str()) << ",";
        }
        out << "},";
        unique_ptr<DateTimePatternGenerator> generator(
            DateTimePatternGenerator::createInstance(Locale(name.c_str()), status));
        check();
        ostringstream dates;
        dates << "{";
        for (int mask = 0; mask < 64; ++mask) {
            string skeleton;
            if (mask & 1) skeleton += "y";
            if (mask & 2) skeleton += mask & 32 ? "MMMM" : "M";
            if (mask & 4) skeleton += "d";
            if (mask & 8) skeleton += "EEEE";
            if ((mask & 16) && calendar != "chinese" && calendar != "dangi") skeleton += "G";
            auto pattern = skeleton.empty() ? 0
                                            : compile_pattern(generator->getBestPattern(
                                                  UnicodeString::fromUTF8(skeleton), status));
            dates << pattern << ",";
            check();
        }
        for (int i = 0; i < 4; ++i) dates << style(name, i, false) << ",";
        dates << "}";
        out << date_patterns.add(dates.str()) << "},";
    }
    out << "},\n    {";
    for (string cal : { "chinese", "dangi" }) {
        auto             name = locale + "@calendar=" + cal + ";numbers=latn";
        SimpleDateFormat fmt(UnicodeString("U"), Locale(name.c_str()), status);
        fmt.setTimeZone(*TimeZone::getGMT());
        int  count;
        auto ys =
            fmt.getDateFormatSymbols()->getYearNames(count, Symbols::FORMAT, Symbols::ABBREVIATED);
        check();
        if (! ys || count != 60) throw runtime_error("expected 60 cyclic year names");
        out << "{{";
        for (int i = 0; i < 60; ++i) out << text(ys[i]) << ",";
        out << "},{";
        // The regular fourth month of 2020 began on April 23, the leap month on May 23.
        for (auto pattern : { "M", "MMM", "MMMM", "MMMMM" }) {
            fmt.applyPattern(UnicodeString(pattern));
            UnicodeString regular, leap;
            fmt.format(UDate(18376.5 * 86400000), regular);
            fmt.format(UDate(18406.5 * 86400000), leap);
            auto i = leap.indexOf(regular);
            if (i < 0) throw runtime_error("inconsistent leap month labels in " + name);
            out << "{" << text(leap.tempSubStringBetween(0, i)) << ","
                << text(leap.tempSubString(i + regular.length())) << "},";
        }
        out << "}},";
    }
    out << "},\n";
}

void generate_locale(ostream& out, string tag) {
    auto locale = tag;
    replace(locale.begin(), locale.end(), '-', '_');
    auto                                 base = locale + "@calendar=gregorian";
    unique_ptr<DateTimePatternGenerator> generator(
        DateTimePatternGenerator::createInstance(Locale(base.c_str()), status));
    check();
    out << "    {" << strings.add(tag) << ", {";
    for (string digits : { "latn", "arab", "arabext" }) {
        auto                 data = locale + "@numbers=" + digits;
        DecimalFormatSymbols decimal(Locale(data.c_str()), status);
        check();
        out << text(decimal.getSymbol(DecimalFormatSymbols::kDecimalSeparatorSymbol)) << ",";
    }
    out << "},\n";
    {
        out << "    {";
        for (int mask = 0; mask < 64; ++mask) {
            string skeleton;
            if (mask & 1) skeleton += mask & 8 ? "h" : "H";
            if (mask & 2) skeleton += "m";
            if (mask & 4) skeleton += "s";
            if (mask & 16) skeleton += "B";
            if (mask & 32) skeleton += "z";
            auto pattern = skeleton.empty() ? 0
                                            : compile_pattern(generator->getBestPattern(
                                                  UnicodeString::fromUTF8(skeleton), status));
            out << pattern << ",";
            check();
        }
        out << "},\n";
    }
    out << "    {";
    for (string cycle : { "h23", "h12" })
        for (int i = 0; i < 4; ++i) out << style(base + ";hours=" + cycle, i, true) << ",";
    out << "}, {";
    for (int i = 0; i < 4; ++i) {
        auto pattern = utf8(generator->getDateTimeFormat(UDateFormatStyle(i), status));
        auto a = pattern.find("{0}"), b = pattern.find("{1}");
        bool time_first = a < b;
        if (! time_first) swap(a, b);
        if (a == string::npos || b == string::npos)
            throw runtime_error("invalid date/time pattern");
        pattern.erase(remove(pattern.begin(), pattern.end(), '\''), pattern.end());
        a = pattern.find('{');
        b = pattern.rfind('{');
        out << "{" << strings.add(pattern.substr(0, a)) << ","
            << strings.add(pattern.substr(a + 3, b - a - 3)) << ","
            << strings.add(pattern.substr(b + 3)) << "," << time_first << "},";
    }
    out << "},\n    {";
    SimpleDateFormat date(UnicodeString("B"), Locale(base.c_str()), status);
    date.setTimeZone(*TimeZone::getGMT());
    check();
    auto    symbols = date.getDateFormatSymbols();
    int32_t count;
    for (auto width : widths) {
        auto days = symbols->getWeekdays(count, Symbols::FORMAT, width);
        out << "{";
        for (int i = 1; i <= 7; ++i) out << text(days[i]) << ",";
        out << "},";
    }
    auto am_pm = symbols->getAmPmStrings(count);
    out << "},{" << text(am_pm[0]) << "," << text(am_pm[1]) << "}, {";
    for (auto pattern : { "B", "BBBB", "BBBBB" }) {
        date.applyPattern(UnicodeString(pattern));
        out << "{";
        for (int i = 0; i < 24; ++i) {
            UnicodeString exact, after;
            out << text(date.format(UDate(i * 3600000), exact)) << ","
                << text(date.format(UDate(i * 3600000 + 1800000), after)) << ",";
        }
        out << "},";
    }
    out << "},\n    ";
    calendars_for(out, locale);
    unique_ptr<TimeZoneNames> names(TimeZoneNames::createInstance(locale.c_str(), status));
    out << "    {";
    for (auto& name : zones) {
        ostringstream row;
        row << "{";
        for (auto kind : { UTZNM_SHORT_STANDARD,
                           UTZNM_SHORT_DAYLIGHT,
                           UTZNM_SHORT_GENERIC,
                           UTZNM_LONG_STANDARD,
                           UTZNM_LONG_DAYLIGHT,
                           UTZNM_LONG_GENERIC }) {
            UnicodeString label;
            UnicodeString canonical;
            TimeZone::getCanonicalID(UnicodeString::fromUTF8(name), canonical, status);
            names->getDisplayName(canonical, kind, 1704067200000., label);
            row << text(label) << ",";
        }
        row << "}";
        out << zone_names.add(row.str()) << ",";
    }
    out << "}},\n";
    check();
}

void dump(const string& decl, Pool& pool) {
    cout << "constexpr " << decl << " = {\n";
    for (const auto& row : pool.entries) cout << "    " << row << ",\n";
    cout << "};\n";
}

void emit_strings() {
    if (strings.entries.size() >= 65536 || tokens.size() >= 65536)
        throw runtime_error("string or token pool overflow");
    cout << "constexpr ref<str> blocks[] = {\n";
    vector<unsigned> offsets;
    unsigned         size = 0;
    for (size_t i = 0; i < strings.entries.size(); ++i) {
        if (i % 128 == 0) size = 0;
        auto& s = strings.entries[i];
        offsets.push_back(size);
        offsets.push_back(size += s.size());
        if (size >= 65536) throw runtime_error("string block overflow");
        cout << "    ";
        literal(cout, s);
        if (i % 128 == 127 || i + 1 == strings.entries.size()) cout << "_str,";
        cout << "\n";
    }
    cout << "};\nconstexpr unsigned short offsets[] = {\n";
    for (size_t i = 0; i < offsets.size(); ++i)
        cout << offsets[i] << "," << (i % 16 == 15 ? "\n" : " ");
    cout << "\n};\n";
}
} // namespace

int main() {
    if (string(U_ICU_VERSION) != "78.3") throw runtime_error("expected ICU 78.3");
    unique_ptr<StringEnumeration> ids(TimeZone::createEnumeration(status));
    check();
    while (auto name = ids->next(nullptr, status)) zones.emplace_back(name);
    check();
    sort(zones.begin(), zones.end());
    strings.add("");
    compile_pattern({});
    ostringstream records;
    for (auto tag : locales) generate_locale(records, tag);
    cout << R"(// Generated by tools/format_data.cpp from ICU4C 78.3. See LICENSE.unicode.
// clang-format off
module liintl:format_data;
import rstd;
using namespace rstd::prelude;
using namespace rstd::literals;
namespace liintl::format_data {
using Index = unsigned short;
struct Token { char field; Index value; };
struct Pattern { Index start, count; };
struct Names { Index months[2][3], eras[3], patterns; };
struct Lunar { Index years[60], leap[4][2]; };
struct Join { Index prefix, separator, suffix; bool time_first; };
struct Data {
    Index tag, decimal[3], times[64], time_styles[8];
    Join join[4];
    Index weekdays[3][7], am_pm[2], periods[3][48];
    Names calendars[)"
         << calendars.size() << "];\n    Lunar lunar[2];\n    Index zones[" << zones.size()
         << "];\n};\n";
    cout << "struct Zone { Index name; int offset; };\nconstexpr Zone zones[] = {\n";
    for (auto& name : zones) {
        unique_ptr<TimeZone> tz(TimeZone::createTimeZone(UnicodeString::fromUTF8(name)));
        int32_t              raw, summer;
        tz->getOffset(1704067200000., false, raw, summer, status);
        cout << "    {" << strings.add(name) << "," << raw / 1000 << "},\n";
    }
    check();
    cout << "};\n";
    emit_strings();
    dump("Index months[][14]", months);
    dump("Index eras[][5]", eras);
    dump("Index zone_names[][6]", zone_names);
    dump("Index date_patterns[][68]", date_patterns);
    dump("Pattern patterns[]", patterns);
    cout << "constexpr Token tokens[] = {\n";
    for (auto t : tokens) cout << "    {'" << t.field << "'," << t.value << "},\n";
    cout << "};\nconstexpr Data locales[] = {\n" << records.str() << "};\n}\n";
}

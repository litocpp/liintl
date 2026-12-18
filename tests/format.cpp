#include <rstd/test/gtest.hpp>
import liintl;
import rstd;
import rstd.test;
using namespace rstd::prelude;
using namespace rstd::literals;
using namespace liintl;

TEST(DateTimeFormat, LocalizedParts) {
    auto            date = date_from_fields(CalendarId::Gregorian, 2024, 12, 26, false).unwrap();
    DateTimeOptions fields;
    fields.year = fields.month = fields.day = "numeric"_str;
    auto locale                             = Locale::parse("en-US"_str).unwrap();
    EXPECT_TRUE(supports_date_locale(locale));
    auto parts = format_datetime(locale, { date }, fields);
    EXPECT_EQ(parts[usize()].type, "month"_str);
    auto result = format_parts(parts);
    EXPECT_EQ(result.as_str(), "12/26/2024"_str);
    fields.month  = "long"_str;
    auto fr       = Locale::parse("fr-FR"_str).unwrap();
    auto december = format_parts(format_datetime(fr, { date }, fields));
    EXPECT_EQ(december.as_str(), "26 décembre 2024"_str);
}

TEST(DateTimeFormat, CalendarAndZone) {
    auto            en = Locale::parse("en"_str).unwrap();
    DateTimeOptions fields;
    fields.calendar = CalendarId::IslamicTbla;
    fields.month    = "long"_str;
    auto result     = format_parts(format_datetime(en, { 10957 }, fields));
    EXPECT_EQ(result.as_str(), "Ramadan"_str);
    fields                = {};
    fields.time_zone_name = "long"_str;
    auto zone = format_parts(format_datetime(en, { 0, 0, "Europe/Vienna"_str, 3600 }, fields));
    EXPECT_EQ(zone.as_str(), "Central European Standard Time"_str);
    fields.time_zone_name = "short"_str;
    auto offset           = format_parts(format_datetime(en, { 0, 0, "+01:00"_str, 3600 }, fields));
    EXPECT_EQ(offset.as_str(), "GMT+1"_str);
}

TEST(DateTimeFormat, HourCycleAndFraction) {
    auto            locale = Locale::parse("en-US-u-hc-h24"_str).unwrap();
    DateTimeOptions fields;
    fields.hour = fields.minute = fields.second = "numeric"_str;
    fields.fractional_second_digits             = 3;
    auto midnight = format_parts(format_datetime(locale, { 0, 123999999 }, fields));
    EXPECT_EQ(midnight.as_str(), "24:00:00.123"_str);
    fields.hour_cycle               = "h23"_str;
    fields.numbering_system         = "arab"_str;
    fields.fractional_second_digits = 0;
    auto local                      = format_parts(format_datetime(locale, { 0, 0 }, fields));
    EXPECT_EQ(local.as_str(), "٠٠:٠٠:٠٠"_str);
}

TEST(DateTimeFormat, CyclicYearsAndLeapMonths) {
    auto            zh = Locale::parse("zh"_str).unwrap();
    DateTimeOptions options;
    options.calendar = CalendarId::Chinese;
    options.year     = "numeric"_str;
    auto june        = date_from_fields(CalendarId::Iso, 2019, 6, 1, false).unwrap();
    auto year        = format_parts(format_datetime(zh, { june }, options));
    EXPECT_EQ(year.as_str(), "2019己亥年"_str);
    auto en       = Locale::parse("en"_str).unwrap();
    options.month = options.day = "numeric"_str;
    auto may                    = date_from_fields(CalendarId::Iso, 2020, 5, 23, false).unwrap();
    auto lunar                  = format_datetime(en, { may }, options);
    EXPECT_EQ(lunar[usize()].type, "month"_str);
    EXPECT_EQ(lunar[usize()].value.as_str(), "4bis"_str);
}

TEST(DateTimeFormat, DayPeriodAndDecimal) {
    auto            en = Locale::parse("en"_str).unwrap();
    DateTimeOptions options;
    options.day_period = "narrow"_str;
    auto noon          = format_parts(format_datetime(en, { 0, 43200000000000 }, options));
    EXPECT_EQ(noon.as_str(), "n"_str);
    options                          = {};
    options.numbering_system         = "arab"_str;
    options.second                   = "numeric"_str;
    options.fractional_second_digits = 3;
    auto fraction = format_parts(format_datetime(en, { 0, 6789000000 }, options));
    EXPECT_EQ(fraction.as_str(), "٦٫٧٨٩"_str);
}

TEST(DateTimeFormat, SharedIntervalFields) {
    auto            locale = Locale::parse("en-US"_str).unwrap();
    DateTimeOptions fields;
    fields.year = fields.day = "numeric"_str;
    fields.month             = "short"_str;
    auto a                   = format_datetime(locale, { 0 }, fields);
    auto b                   = format_datetime(locale, { 2 }, fields);
    auto range               = date_range(locale, fields, rstd::move(a), rstd::move(b));
    EXPECT_EQ(format_parts(range.pieces).as_str(), "Jan 1 – 3, 1970"_str);
    EXPECT_EQ(range.source(usize(0)), "shared"_str);
    EXPECT_EQ(range.source(usize(2)), "startRange"_str);
    EXPECT_EQ(range.source(usize(4)), "endRange"_str);
}

TEST(DateTimeFormat, IntervalSources) {
    auto            en = Locale::parse("en-US"_str).unwrap();
    DateTimeOptions o;
    o.year = o.day = "numeric"_str;
    o.month        = "long"_str;
    auto day       = [&](int d) {
        return format_datetime(en, { d }, o);
    };
    auto same = date_range(en, o, day(0), day(0));
    for (usize i {}; i < same.pieces.len(); ++i) EXPECT_EQ(same.source(i), "shared"_str);
    auto interval = date_range(en, o, day(0), day(1));
    EXPECT_EQ(interval.source(usize()), "shared"_str);
    EXPECT_EQ(interval.source(interval.separator - usize(1)), "startRange"_str);
    EXPECT_EQ(interval.source(interval.separator), "shared"_str);
    EXPECT_EQ(interval.source(interval.separator + usize(1)), "endRange"_str);
    EXPECT_EQ(interval.source(interval.pieces.len() - usize(1)), "shared"_str);
}

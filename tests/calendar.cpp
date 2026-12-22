#include <rstd/test/gtest.hpp>
import liintl;
import rstd;
import rstd.test;
using namespace rstd::prelude;
using namespace rstd::literals;
using namespace liintl;

TEST(Calendar, RoundTrip) {
    constexpr rstd::int64_t samples[] = { -100000001, -719162, -25567, -1,
                                          0,          10957,   47847,  100000000 };
    for (auto name : calendar_names) {
        auto id = calendar_id(name).unwrap();
        EXPECT_EQ(calendar_name(id), name);
        for (auto date : samples) {
            auto d = fields(id, date);
            EXPECT_EQ(date_from_fields(id, d.year, d.month, d.day, false).unwrap(), date);
            EXPECT_EQ(month_from_code(id, d.year, d.code, false).unwrap(), d.month);
            if (has_eras(id)) EXPECT_EQ(year_from_era(id, d.era, d.era_year).unwrap(), d.year);
            auto shifted = add_months(id, date, 0, 241, true).unwrap();
            EXPECT_EQ(month_distance(id, date, shifted), 241);
        }
    }
}

TEST(Calendar, GregorianMonths) {
    using enum CalendarId;
    auto leap = date_from_fields(Iso, 2000, 2, 29, false).unwrap();
    for (auto id : { Iso, Gregorian, Japanese, Buddhist, Roc }) {
        auto date = fields(id, leap);
        EXPECT_EQ(date.year, id == Buddhist ? 2543 : id == Roc ? 89 : 2000);
        EXPECT_EQ(date.day_of_year, 60u);
        EXPECT_EQ(date.days_in_year, 366u);
        EXPECT_EQ(date.days_in_month, 29u);
        EXPECT_EQ(date_from_fields(id, date.year, 2, 31, true).unwrap(), leap);
        EXPECT_TRUE(date_from_fields(id, date.year, 2, 31, false).is_none());
    }
}

TEST(Calendar, LeapMonths) {
    using enum CalendarId;
    auto adar = date_from_fields(Hebrew, 5784, 6, 30, false).unwrap();
    EXPECT_EQ(fields(Hebrew, adar).code.number, 5u);
    EXPECT_TRUE(fields(Hebrew, adar).code.leap);
    EXPECT_FALSE(add_months(Hebrew, adar, 1, 0, false).is_some());
    auto next = fields(Hebrew, add_months(Hebrew, adar, 1, 0, true).unwrap());
    EXPECT_EQ(next.code.number, 6u);
    EXPECT_EQ(next.day, 29u);
    EXPECT_EQ(month_from_code(Chinese, 2020, { 4, true }, false).unwrap(), 5u);
    EXPECT_EQ(month_from_code(Dangi, 2021, { 4, true }, true).unwrap(), 4u);
    EXPECT_FALSE(month_from_code(Chinese, 2021, { 4, true }, false).is_some());
    auto rare = month_day_reference(Chinese, { 11, true }, 29, false).unwrap();
    EXPECT_EQ(fields(Chinese, rare).year, 2033);
    EXPECT_FALSE(month_day_reference(Chinese, { 11, true }, 30, false).is_some());
}

TEST(Calendar, EraBoundaries) {
    using enum CalendarId;
    auto start = date_from_fields(Japanese, 2019, 5, 1, false).unwrap();
    EXPECT_EQ(fields(Japanese, start - 1).era, "heisei"_str);
    EXPECT_EQ(fields(Japanese, start).era, "reiwa"_str);
    EXPECT_EQ(fields(Japanese, start).era_year, 1);
    EXPECT_EQ(year_from_era(Ethiopic, "aa"_str, 5499).unwrap(), -1);
    EXPECT_EQ(year_from_era(Gregorian, "bc"_str, 1).unwrap(), 0);
    EXPECT_EQ(calendar_name(calendar_id("ISLAMICC"_str).unwrap()), "islamic-civil"_str);
}

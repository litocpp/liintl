#include <rstd/test/gtest.hpp>
import liintl;
import rstd;
import rstd.test;
using namespace liintl;

TEST(Calendar, Difference) {
    auto id = CalendarId::Hebrew;
    auto a  = date_from_fields(id, 5784, 5, 1, false).unwrap();
    auto b  = date_from_fields(id, 5785, 5, 1, false).unwrap();
    EXPECT_EQ(date_difference(id, a, b, true).unwrap().years, 1);
    EXPECT_EQ(date_difference(id, a, b, false).unwrap().months, 13);
    EXPECT_EQ(date_difference(id, b, a, false).unwrap().months, -13);
    id        = CalendarId::Gregorian;
    a         = date_from_fields(id, 2024, 2, 29, false).unwrap();
    b         = date_from_fields(id, 2025, 2, 28, false).unwrap();
    auto span = date_difference(id, a, b, true).unwrap();
    EXPECT_EQ(span.years, 0);
    EXPECT_EQ(span.months, 11);
    EXPECT_EQ(span.days, 30);
}

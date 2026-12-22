#include <rstd/test/gtest.hpp>
import liintl;
import rstd;
import rstd.test;
using namespace rstd::prelude;
using namespace rstd::literals;
using namespace liintl;

TEST(Number, DecimalRounding) {
    DigitOptions opt;
    opt.increment    = 25;
    opt.max_fraction = opt.min_fraction = 2;
    EXPECT_EQ(round_decimal("1.375"_str, opt).digits.as_str(), "150"_str);
    opt.mode = "halfEven"_str;
    EXPECT_EQ(round_decimal("-1.125"_str, opt).digits.as_str(), "100"_str);
    opt                 = {};
    opt.min_significant = opt.max_significant = 3;
    auto small                                = round_decimal("9.999e-4"_str, opt);
    EXPECT_EQ(small.digits.as_str(), "000100"_str);
    EXPECT_EQ(small.point, 1);
}

static auto rendered(Vec<NumberPart> parts) -> String {
    String result;
    for (const auto& part : parts) result.push_str(part.value);
    return result;
}

TEST(Number, ExactDecimalAndLocalizedParts) {
    auto          locale = Locale::parse("en-IN"_str).unwrap();
    NumberOptions opt;
    auto          large = rendered(format_number(locale, opt, "12345678901234567890"_str));
    EXPECT_EQ(large.as_str(), "1,23,45,67,89,01,23,45,67,890"_str);
    opt.notation = "engineering"_str;
    auto carry   = rendered(format_number(locale, opt, "999.9999"_str));
    EXPECT_EQ(carry.as_str(), "1E3"_str);
    opt.notation            = "standard"_str;
    opt.style               = "unit"_str;
    opt.unit                = String::make("second"_str);
    opt.unit_display        = "long"_str;
    opt.digits.max_fraction = 9;
    auto duration           = rendered(format_number(locale, opt, "-1000000001e-9"_str));
    EXPECT_EQ(duration.as_str(), "-1.000000001 seconds"_str);
    auto negative_zero = rendered(format_number(locale, opt, "-0"_str));
    EXPECT_EQ(negative_zero.as_str(), "-0 seconds"_str);
}

TEST(Number, LocalizedUnitsAndCurrencies) {
    NumberOptions opt;
    opt.style        = "unit"_str;
    opt.unit_display = "long"_str;
    opt.unit         = String::make("minute"_str);
    auto de          = Locale::parse("de"_str).unwrap();
    auto result      = rendered(format_number(de, opt, "1"_str));
    EXPECT_EQ(result.as_str(), "1 Minute"_str);
    opt.unit = String::make("second"_str);
    auto fr  = Locale::parse("fr"_str).unwrap();
    result   = rendered(format_number(fr, opt, "2"_str));
    EXPECT_EQ(result.as_str(), "2\u00a0secondes"_str);
    opt.style    = "currency"_str;
    opt.currency = String::make("JPY"_str);
    auto ja      = Locale::parse("ja"_str).unwrap();
    result       = rendered(format_number(ja, opt, "4"_str));
    EXPECT_EQ(result.as_str(), "￥4"_str);
    opt.currency = String::make("ZZZ"_str);
    result       = rendered(format_number(ja, opt, "5"_str));
    EXPECT_EQ(result.as_str(), "ZZZ\u00a05"_str);
}

TEST(Number, RangeParts) {
    auto          locale = Locale::parse("en-US"_str).unwrap();
    NumberOptions opt;
    opt.style               = "currency"_str;
    opt.currency            = String::make("USD"_str);
    opt.digits.max_fraction = 0;
    auto range              = format_number_range(locale, opt, "3"_str, "5"_str);
    ASSERT_EQ(range.len(), usize(5));
    EXPECT_EQ(range[usize()].source, "startRange"_str);
    EXPECT_EQ(range[usize(2)].source, "shared"_str);
    EXPECT_EQ(range[usize(4)].source, "endRange"_str);
    auto same = rendered(format_number_range(locale, opt, "2.999"_str, "3.001"_str));
    EXPECT_EQ(same.as_str(), "~$3"_str);
}

TEST(DurationFormat, ExactSeconds) {
    DurationFormat format;
    format.list.locale = Locale::parse("en"_str).unwrap();
    format.list.type   = "unit"_str;
    format.numbering   = String::make("latn"_str);
    format.units[4]    = "numeric"_str;
    format.units[5] = format.units[6] = "2-digit"_str;
    format.units[7] = format.units[8] = format.units[9] = "numeric"_str;
    format.fraction                                     = 6;
    String values[10];
    for (auto& v : values) v = String::make("0"_str);
    values[4] = String::make("1"_str);
    values[6] = String::make("2000123999"_str);
    String result;
    for (auto& part : format.format(values, true)) result.push_str(part.value);
    EXPECT_EQ(result.as_str(), "-1:00:02.000123"_str);
}

TEST(DurationFormat, DigitalNanoseconds) {
    DurationFormat fmt;
    fmt.list.locale = Locale::parse("en-US"_str).unwrap();
    fmt.units[4] = fmt.units[7] = "numeric"_str;
    fmt.units[5] = fmt.units[6] = "2-digit"_str;
    String values[10];
    for (auto& v : values) v = String::make("0"_str);
    values[4]     = String::make("3"_str);
    values[6]     = String::make("4000000001"_str);
    auto   pieces = fmt.format(values, true);
    String text;
    for (auto& piece : pieces) text.push_str(piece.value.as_str());
    EXPECT_EQ(text.as_str(), "-3:00:04.000000001"_str);
}

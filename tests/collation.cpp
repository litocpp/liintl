#include <rstd/test/gtest.hpp>
import liintl;
import rstd;
import rstd.test;
using namespace rstd::prelude;
using namespace rstd::literals;
using namespace liintl;

namespace
{
auto order(const Collator& collator, ref<str> a, ref<str> b) -> int {
    auto points = [](ref<str> input) {
        Vec<unsigned> output;
        auto          chars = input.chars();
        while (auto c = chars.next()) output.push(unsigned(c->to_primitive()));
        return output;
    };
    auto x = points(a), y = points(b);
    return collator.compare(x.as_slice(), y.as_slice()).unwrap();
}
} // namespace

TEST(Collator, CanonicalAndTailored) {
    auto de       = Locale::parse("de"_str).unwrap();
    auto standard = Collator::resolve(de, {});
    EXPECT_EQ(order(standard, "ß"_str, "ß"_str), 0);
    EXPECT_EQ(order(standard, "ö"_str, "o\u0308"_str), 0);
    EXPECT_EQ(order(standard, "Ä"_str, "AE"_str), -1);
    auto phonebook = Collator::resolve(Locale::parse("de-u-co-phonebk"_str).unwrap(), {});
    EXPECT_EQ(order(phonebook, "od"_str, "ö"_str), -1);
    EXPECT_EQ(order(phonebook, "ö"_str, "off"_str), -1);
    auto se = Collator::resolve(Locale::parse("sv"_str).unwrap(), {});
    EXPECT_EQ(order(se, "z"_str, "å"_str), -1);
}

TEST(Collator, Options) {
    auto             en = Locale::parse("en-u-kn-kf-upper"_str).unwrap();
    CollationOptions options;
    options.ignore_punctuation = Some(true);
    auto collator              = Collator::resolve(en, options);
    EXPECT_EQ(order(collator, "a2"_str, "a10"_str), -1);
    EXPECT_EQ(order(collator, "a002"_str, "a2"_str), 0);
    EXPECT_EQ(order(collator, "a* b"_str, "ab"_str), 0);
    EXPECT_EQ(order(collator, "A"_str, "a"_str), -1);
    options.sensitivity = "case"_str;
    auto by_case        = Collator::resolve(en, options);
    EXPECT_EQ(order(by_case, "é"_str, "e"_str), 0);
    EXPECT_EQ(order(by_case, "é"_str, "E"_str), 1);
}

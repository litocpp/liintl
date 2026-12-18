#include <rstd/test/gtest.hpp>
import liintl;
import rstd;
import rstd.test;
using namespace rstd::prelude;
using namespace rstd::literals;
using namespace liintl;

TEST(Locale, LanguageAndExtensions) {
    auto tag  = Locale::parse("sh-hR-U-KN-yes-ca-islamicc-t-iw-x-PRIV"_str).unwrap();
    auto name = tag.to_string();
    EXPECT_EQ(name.as_str(), "sr-Latn-HR-t-he-u-ca-islamic-civil-kn-x-priv"_str);
    EXPECT_TRUE(tag.keyword("kn"_str).unwrap().is_empty());
    EXPECT_TRUE(tag.set_region("su"_str));
    EXPECT_TRUE(tag.set_language("hy"_str));
    tag.canonicalize();
    EXPECT_EQ(tag.region(), "AM"_str);
    EXPECT_TRUE(Locale::parse("en-foo"_str).is_none());
    EXPECT_TRUE(Locale::parse("zh-t-sl-rozaj-rozaj"_str).is_none());
    EXPECT_TRUE(Locale::parse("fr-U-ca-u-nu"_str).is_none());
    EXPECT_TRUE(Locale::parse("en-u-kn-x-"_str).is_none());
}

TEST(Locale, Preferences) {
    auto locale = Locale::parse("fr-CA-u-fw-fri-rg-uszzzz"_str).unwrap();
    EXPECT_EQ(locale.week_info().first_day, 5);
    auto region = locale.effective_region();
    EXPECT_EQ(region.as_str(), "US"_str);
    EXPECT_EQ(locale.preferences("hc"_str)[usize()], "h12"_str);
    auto maximal = locale.maximize();
    EXPECT_EQ(maximal.script(), "Latn"_str);
    auto minimal = maximal.minimize().to_string();
    EXPECT_EQ(minimal.as_str(), "fr-CA-u-fw-fri-rg-uszzzz"_str);
    EXPECT_EQ(Locale::parse("und-Arab"_str).unwrap().direction(), "rtl"_str);
    EXPECT_TRUE(Locale::parse("en-Zzzz"_str).unwrap().direction().is_empty());
}

TEST(Locale, PluralOperands) {
    auto en      = Locale::parse("en"_str).unwrap();
    auto ordinal = PluralRules(en, true);
    EXPECT_EQ(ordinal.select("22"_str, 2), PluralCategory::Two);
    EXPECT_EQ(ordinal.select("112"_str, 3), PluralCategory::Other);
    EXPECT_EQ(PluralRules(en).select("10"_str, 1), PluralCategory::Other);
    EXPECT_EQ(PluralRules(en).select("1"_str, 1), PluralCategory::One);
    auto fr = PluralRules(Locale::parse("fr"_str).unwrap());
    EXPECT_EQ(fr.select("1"_str, 1, 6), PluralCategory::Many);
    EXPECT_EQ(fr.select("15"_str, 1, 6), PluralCategory::Many);
    EXPECT_EQ(fr.select("1"_str, 1, -6), PluralCategory::One);
    auto polish = PluralRules(Locale::parse("pl"_str).unwrap());
    EXPECT_EQ(polish.select("12345678912345678922"_str, 20), PluralCategory::Few);
    EXPECT_EQ(polish.select("22"_str, 1), PluralCategory::Other);
    EXPECT_EQ(PluralRules(en).range(PluralCategory::Other, PluralCategory::One),
              PluralCategory::Other);
}

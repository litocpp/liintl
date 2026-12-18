#include <rstd/test/gtest.hpp>
import liintl;
import liunicode;
import rstd;
import rstd.test;
using namespace rstd::prelude;
using namespace rstd::literals;
using namespace liintl;

TEST(Casing, LocaleContexts) {
    auto               tr        = Locale::parse("tr-TR"_str).unwrap();
    auto               lt        = Locale::parse("lt"_str).unwrap();
    constexpr unsigned letters[] = { 'I', 0x0323, 0x0307, 'I', 0x0300, 0x0307, 0x03a3 };
    auto               lower =
        locale_case(tr, slice<unsigned>::from_array(letters), liunicode::Case::Lower).unwrap();
    EXPECT_EQ(lower.len(), usize(6));
    EXPECT_EQ(lower[usize()], unsigned('i'));
    EXPECT_EQ(lower[usize(2)], 0x0131u);
    EXPECT_EQ(lower[usize(5)], 0x03c2u);
    constexpr unsigned soft[] = { 'i', 0x0323, 0x0307, 'j', 0x0300, 0x0307 };
    auto               upper =
        locale_case(lt, slice<unsigned>::from_array(soft), liunicode::Case::Upper).unwrap();
    EXPECT_EQ(upper.len(), usize(5));
    EXPECT_EQ(upper[usize(2)], unsigned('J'));
    EXPECT_EQ(upper[usize(4)], 0x0307u);
}

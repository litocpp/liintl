export module liintl:locale_plural;
import :table;
import :locale;
import :locale_plural_data;
import rstd;
using namespace rstd::prelude;
using namespace rstd::literals;

namespace liintl::plural_data
{
template<rstd::size_t N>
auto lookup(const Entry (&table)[N], ref<str> name) -> int {
    unsigned begin = 0, end = N;
    while (begin < end) {
        auto mid = (begin + end) / 2;
        if (table_at(table, mid).name == name) return int(table_at(table, mid).rules);
        if (table_at(table, mid).name < name)
            begin = mid + 1;
        else
            end = mid;
    }
    return -1;
}

template<rstd::size_t N>
auto resolve(const Entry (&table)[N], const Locale& locale) -> int {
    auto id = lookup(table, locale.base_name());
    if (id < 0) id = lookup(table, locale.language());
    if (id < 0) id = lookup(table, "root"_str);
    return id;
}
} // namespace liintl::plural_data

export namespace liintl
{
inline constexpr ref<str> plural_categories[] = {
    "zero"_str, "one"_str, "two"_str, "few"_str, "many"_str, "other"_str,
};
enum class PluralCategory
{
    Zero,
    One,
    Two,
    Few,
    Many,
    Other
};
inline auto plural_name(PluralCategory category) -> ref<str> {
    return table_at(plural_categories, unsigned(category));
}
inline auto supports_plural_locale(const Locale& locale) -> bool {
    return plural_data::lookup(plural_data::plurals, locale.language()) >= 0 ||
           plural_data::lookup(plural_data::ordinals, locale.language()) >= 0;
}
class PluralRules {
    int id_, ranges_;

public:
    explicit PluralRules(const Locale& locale, bool ordinal = false)
        : id_(ordinal ? plural_data::resolve(plural_data::ordinals, locale)
                      : plural_data::resolve(plural_data::plurals, locale)),
          ranges_(plural_data::resolve(plural_data::ranges, locale)) {}

    auto includes(PluralCategory category) const -> bool {
        return (table_at(plural_data::masks, id_) & (1u << unsigned(category))) != 0;
    }
    auto select(ref<str> digits, int point, int exponent = 0) const -> PluralCategory {
        // All CLDR divisors divide 10^6. Preserve both the low digits and large-value comparisons.
        auto append = [](int value, int digit) {
            auto n = value * 10 + digit;
            return n < 1000000 ? n : n % 1000000 + 1000000;
        };
        // CLDR defines i, v, f and t on the expanded number, e on the displayed exponent.
        auto position = rstd::int64_t(point) + exponent;
        int  integer {}, fraction {}, trimmed {};
        auto visible = position < 0 ? -position : 0;
        for (auto byte : digits.as_bytes()) {
            if (byte < u8('0') || byte > u8('9')) return PluralCategory::Other;
            auto digit = byte.to_primitive() - '0';
            if (position > 0) {
                --position;
                integer = append(integer, digit);
            } else {
                ++visible;
                fraction = append(fraction, digit);
                if (digit != 0) trimmed = fraction;
            }
        }
        while (position-- > 0 && integer != 0 && integer != 1000000) integer = append(integer, 0);
        return PluralCategory(plural_data::select(
            id_, integer, visible > 1000000 ? 1000000 : int(visible), fraction, trimmed, exponent));
    }
    auto range(PluralCategory start, PluralCategory end) const -> PluralCategory {
        if (ranges_ < 0) return PluralCategory::Other;
        return PluralCategory(table_at(table_at(plural_data::range_result, ranges_),
                                       unsigned(start) * 6 + unsigned(end)));
    }
};
} // namespace liintl

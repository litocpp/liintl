export module liintl:locale_relative;
import :table;
import :locale;
import :locale_plural;
import :number;
import :locale_relative_data;
import rstd;
using namespace rstd::prelude;
using namespace rstd::literals;

namespace liintl::relative_data
{
auto lookup(const Locale& locale) -> Option<ref<Data>> {
    for (const auto& data : locales)
        if (data.language == locale.language()) return Some(ref<Data>::from_ref(data));
    return None();
}
auto unit_index(ref<str> unit) -> int {
    auto singular = unit.strip_suffix("s"_str);
    if (singular) unit = *singular;
    int index = 0;
    for (auto candidate : units) {
        if (candidate == unit) return index;
        ++index;
    }
    return -1;
}
} // namespace liintl::relative_data

export namespace liintl
{
inline auto supports_relative_locale(const Locale& locale) -> bool {
    return relative_data::lookup(locale).is_some() && supports_number_locale(locale);
}
struct RelativeTimePart {
    ref<str> type;
    String   value;
    ref<str> unit;
};

struct RelativeTimeFormat {
    Locale        locale;
    NumberOptions number;
    ref<str>      style { "long"_str }, numeric { "always"_str };

    auto format(ref<str> magnitude, bool negative, ref<str> unit) const
        -> Option<Vec<RelativeTimePart>> {
        auto row   = relative_data::lookup(locale);
        auto index = relative_data::unit_index(unit);
        if (! row || index < 0) return None();
        auto                  width    = style == "long"_str ? 0 : style == "short"_str ? 1 : 2;
        auto&                 patterns = table_at(row->get().patterns, index * 3 + width);
        Vec<RelativeTimePart> result;
        auto                  literal = [&](ref<str> value) {
            if (! value.is_empty())
                result.push(RelativeTimePart { "literal"_str, String::make(value), {} });
        };
        if (numeric == "auto"_str && magnitude.len() == usize(1) && magnitude[usize()] >= u8('0') &&
            magnitude[usize()] <= u8('2')) {
            auto n   = int(magnitude[usize()].to_primitive()) - '0';
            auto key = table_at(patterns, 2 + (negative ? -n : n));
            if (key) {
                literal(table_at(relative_data::patterns, key));
                return Some(rstd::move(result));
            }
        }
        auto rounded  = round_decimal(magnitude, number.digits);
        auto category = PluralRules(locale).select(rounded.digits, rounded.point);
        auto pattern  = table_at(relative_data::patterns,
                                 table_at(patterns, (negative ? 5 : 11) + unsigned(category)));
        auto pair     = pattern.split_once("{0}"_str);
        if (! pair)
            literal(pattern);
        else {
            literal(pair->get<0>());
            auto parts = format_number(locale, number, magnitude);
            for (auto& part : parts)
                result.push(RelativeTimePart {
                    part.type, rstd::move(part.value), table_at(relative_data::units, index) });
            literal(pair->get<1>());
        }
        return Some(rstd::move(result));
    }
};
} // namespace liintl

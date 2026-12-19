export module liintl:list;
import :table;
import :locale;
import :patterns;
import rstd;
using namespace rstd::prelude;
using namespace rstd::literals;

namespace liintl::patterns
{
auto lookup(const Locale& locale) -> Option<ref<Data>> {
    Option<ref<Data>> base;
    for (auto& row : patterns) {
        if (row.language != locale.language()) continue;
        if (row.region.is_empty())
            base = Some(ref<Data>::from_ref(row));
        else if (row.region == locale.region() || row.region == locale.script())
            return Some(ref<Data>::from_ref(row));
    }
    return base;
}
} // namespace liintl::patterns
export namespace liintl
{
inline auto supports_list_locale(const Locale& locale) -> bool {
    return patterns::lookup(locale).is_some();
}
struct ListFormat {
    Locale   locale;
    ref<str> type { "conjunction"_str }, style { "long"_str };

    auto separator(unsigned index, unsigned count, ref<str> next) const -> ref<str> {
        if (! index || index >= count) return ""_str;
        auto row = patterns::lookup(locale);
        if (! row) row = Some(ref<patterns::Data>::from_ref(table_at(patterns::patterns, 0)));
        auto offset = type == "unit"_str ? 6 : type == "disjunction"_str ? 3 : 0;
        offset += style == "narrow"_str ? 2 : style == "short"_str ? 1 : 0;
        auto position = count == 2 ? 0 : index + 1 == count ? 3 : index == 1 ? 1 : 2;
        auto join     = table_at(table_at(row->get().separators, offset), position);
        if (locale.language() == "es"_str && ! next.is_empty()) {
            auto begin = [&](unsigned i) -> unsigned {
                return usize(i) < next.len() ? next[usize(i)].to_primitive() | 32 : 0;
            };
            if (join == " y "_str && (begin(0) == 'i' || (begin(0) == 'h' && begin(1) == 'i' &&
                                                          begin(2) != 'a' && begin(2) != 'e')))
                return " e "_str;
            if (join == " o "_str &&
                (begin(0) == 'o' || begin(0) == '8' || (begin(0) == 'h' && begin(1) == 'o')))
                return " u "_str;
        }
        return join;
    }
    auto time_separator() const -> ref<str> {
        auto row = patterns::lookup(locale);
        return row ? row->get().time : ":"_str;
    }
};
} // namespace liintl

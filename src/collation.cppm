export module liintl:collation;
import :table;
import :locale;
import :collation_data;
import liunicode;
import rstd;
using namespace rstd::prelude;
using namespace rstd::literals;

export namespace liintl
{
inline constexpr ref<str> supported_collations[] = { "emoji"_str,
                                                     "eor"_str,
                                                     "phonebk"_str,
                                                     "trad"_str };

inline auto supports_collation_locale(const Locale& locale) -> bool {
    constexpr ref<str> languages[] = {
        "cs"_str, "da"_str, "de"_str, "en"_str, "es"_str, "fr"_str, "it"_str,
        "ja"_str, "nl"_str, "pl"_str, "pt"_str, "sv"_str, "th"_str, "tr"_str,
    };
    for (auto language : languages)
        if (locale.language() == language) return true;
    return false;
}

inline auto available_collations(const Locale& locale) -> Vec<ref<str>> {
    Vec<ref<str>> result;
    for (auto type : supported_collations) {
        if (type == "phonebk"_str && locale.language() != "de"_str) continue;
        if (type == "trad"_str && locale.language() != "es"_str) continue;
        result.push(ref<str>(type));
    }
    return result;
}

struct CollationOptions {
    bool         search {};
    ref<str>     sensitivity { "variant"_str }, case_first {}, collation {};
    Option<bool> numeric {}, ignore_punctuation {};
};

struct Collator {
    Locale   locale;
    bool     search {}, numeric {}, ignore_punctuation {};
    ref<str> sensitivity { "variant"_str }, case_first { "false"_str }, collation { "default"_str };

    static auto resolve(const Locale& requested, const CollationOptions& options) -> Collator;
    auto        compare(slice<unsigned> left, slice<unsigned> right) const
        -> Result<int, liunicode::Error>;
};
} // namespace liintl

namespace liintl::collation_data
{
using Text = ref<str>;

auto select(const Collator& collator) -> const Table& {
    auto language = collator.locale.language();
    auto type     = collator.collation;
    Text name     = language;
    if (collator.search && language == "de"_str)
        name = "de-u-co-search"_str;
    else if (type == "phonebk"_str)
        name = "de-u-co-phonebk"_str;
    else if (type == "trad"_str)
        name = "es-u-co-trad"_str;
    else if (type == "emoji"_str)
        name = "en-u-co-emoji"_str;
    else if (type == "eor"_str)
        name = "en-u-co-eor"_str;
    for (auto& table : tables)
        if (name == table.name) return table;
    return table_at(tables, 0);
}

auto contraction(const Table& table, slice<unsigned> input, usize i) -> Option<Match> {
    auto     cp = input[i];
    unsigned lo = table.begin_match, hi = table.end_match;
    while (lo < hi) {
        auto mid = (lo + hi) / 2;
        if (table_at(matches, mid).prefix < cp)
            lo = mid + 1;
        else
            hi = mid;
    }
    Option<Match> longest;
    while (lo < table.end_match && table_at(matches, lo).prefix == cp) {
        auto& m = table_at(matches, lo++);
        if (usize(m.length) > input.len() - i || (longest && longest->length >= m.length)) continue;
        unsigned n = 1;
        while (n < m.length && input[i + usize(n)] == table_at(sequences, m.offset + n)) ++n;
        if (n == m.length) longest = Some(Match(m));
    }
    return longest;
}

auto lookup(const Table& table, unsigned cp) -> Option<Row> {
    unsigned lo = table.first, hi = table.last;
    while (lo < hi) {
        auto mid = (lo + hi) / 2;
        if (cp < table_at(rows, mid).first)
            hi = mid;
        else if (cp > table_at(rows, mid).last)
            lo = mid + 1;
        else
            return Some(Row(table_at(rows, mid)));
    }
    return None();
}

auto digit(unsigned cp) -> int {
    unsigned lo = 0, hi = sizeof(zero_digits) / sizeof(zero_digits[0]);
    while (lo < hi) {
        auto mid = (lo + hi) / 2;
        if (cp < table_at(zero_digits, mid))
            hi = mid;
        else if (cp >= table_at(zero_digits, mid) + 10)
            lo = mid + 1;
        else
            return int(cp - table_at(zero_digits, mid));
    }
    return -1;
}

struct Key {
    Vec<unsigned> primary;
    Vec<unsigned> secondary;
    Vec<unsigned> tertiary;

    void number(slice<unsigned> input, usize& i) {
        while (i < input.len() && digit(input[i]) == 0) ++i;
        auto start = i;
        while (i < input.len() && digit(input[i]) >= 0) ++i;
        primary.push(unsigned(zero_weight));
        auto size = (i - start).to_primitive();
        primary.push(unsigned(rstd::uint64_t(size) >> 32));
        primary.push(unsigned(size));
        for (auto j = start; j < i; ++j) primary.push(unsigned(digit(input[j])));
    }

    Key(const Collator& options, slice<unsigned> input) {
        auto& table     = select(options);
        auto  variant   = options.sensitivity == "variant"_str;
        auto  accent    = variant || options.sensitivity == "accent"_str;
        auto  case_only = options.sensitivity == "case"_str;
        auto  upper     = options.case_first == "upper"_str;
        bool  variable  = false;
        auto  element   = [&](unsigned weight) {
            auto p            = weight >> 16;
            auto s            = (weight >> 8) & 255;
            auto t            = weight & 255;
            bool continuation = (t & 0xc0) == 0xc0;
            if (p && ! continuation) variable = options.ignore_punctuation && p <= variable_top;
            if (variable) return;
            if (p) primary.push(unsigned(p));
            if (s && accent) secondary.push(unsigned(s));
            if (variant && (t & 0x3f))
                tertiary.push(unsigned(upper && ! continuation && p ? t ^ 0x80 : t));
        };
        auto many = [&](unsigned start, unsigned count) {
            for (unsigned j = 0; j < count; ++j) element(table_at(sequences, start + j));
        };
        for (usize i {}; i < input.len();) {
            auto cp = input[i];
            if (options.numeric && digit(cp) >= 0) {
                variable = false;
                number(input, i);
                continue;
            }
            auto match = contraction(table, input, i);
            if (! match && &table != tables) match = contraction(table_at(tables, 0), input, i);
            if (match) {
                many(match->weights, match->count);
                i += usize(match->length);
            } else {
                ++i;
                auto row = lookup(table, cp);
                if (! row && &table != tables) row = lookup(table_at(tables, 0), cp);
                if (! row) {
                    // Keep unassigned scalars and untailored ideographs distinct.
                    variable = false;
                    primary.push(0xfffeu);
                    primary.push(unsigned(cp));
                } else if (row->count > 1)
                    many(row->base, row->count);
                else {
                    auto value = row->base + (cp - row->first) * row->step;
                    if (row->count == 1) {
                        element((value & 0xffff0000u) | 0x505u);
                        element((value << 16) | 0xc0u);
                    } else
                        element(value);
                }
            }
            if (case_only && ! variable && liunicode::cased(cp)) {
                auto lower   = liunicode::lowercase(cp);
                bool capital = lower.size != 1 || lower.first != cp;
                tertiary.push(unsigned(capital != upper));
            }
        }
    }
    auto compare(const Key& right) const -> int {
        auto order = [](const Vec<unsigned>& a, const Vec<unsigned>& b) {
            auto n = a.len() < b.len() ? a.len() : b.len();
            for (usize i {}; i < n; ++i)
                if (a[i] != b[i]) return a[i] < b[i] ? -1 : 1;
            return a.len() < b.len() ? -1 : int(a.len() != b.len());
        };
        if (auto result = order(primary, right.primary)) return result;
        if (auto result = order(secondary, right.secondary)) return result;
        return order(tertiary, right.tertiary);
    }
};
} // namespace liintl::collation_data

namespace liintl
{
auto Collator::resolve(const Locale& requested, const CollationOptions& options) -> Collator {
    Collator result;
    result.locale = requested.base();
    result.search = options.search;
    result.ignore_punctuation =
        options.ignore_punctuation ? *options.ignore_punctuation : requested.language() == "th"_str;
    result.sensitivity = options.sensitivity;
    if (! options.search) {
        auto co = requested.keyword("co"_str);
        for (auto type : available_collations(requested)) {
            if (type == options.collation) {
                result.collation = type;
                break;
            }
            if (co && type == *co) result.collation = type;
        }
        if (co && *co == result.collation && result.collation != "default"_str)
            result.locale.set_keyword("co"_str, *co);
    }
    if (auto kn = requested.keyword("kn"_str);
        kn && (kn->is_empty() || *kn == "true"_str || *kn == "false"_str)) {
        result.numeric = *kn != "false"_str;
        if (! options.numeric || *options.numeric == result.numeric)
            result.locale.set_keyword("kn"_str, result.numeric ? "true"_str : "false"_str);
    }
    if (options.numeric) result.numeric = *options.numeric;
    if (auto kf = requested.keyword("kf"_str)) {
        constexpr ref<str> choices[] = { "false"_str, "upper"_str, "lower"_str };
        for (auto choice : choices)
            if (choice == *kf) {
                result.case_first = choice;
                if (options.case_first.is_empty() || options.case_first == choice)
                    result.locale.set_keyword("kf"_str, choice);
            }
    }
    if (! options.case_first.is_empty()) result.case_first = options.case_first;
    return result;
}

auto Collator::compare(slice<unsigned> left, slice<unsigned> right) const
    -> Result<int, liunicode::Error> {
    auto a = liunicode::normalize(left, liunicode::Normalization::NFD);
    if (a.is_err()) return Err(a.unwrap_err());
    auto b = liunicode::normalize(right, liunicode::Normalization::NFD);
    if (b.is_err()) return Err(b.unwrap_err());
    collation_data::Key x(*this, a->as_slice()), y(*this, b->as_slice());
    return Ok(x.compare(y));
}
} // namespace liintl

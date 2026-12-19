export module liintl:interval;
import :table;
import :locale;
import :list;
import :format;
import :patterns;
import rstd;
using namespace rstd::prelude;
using namespace rstd::literals;

export namespace liintl
{
struct DateRange {
    Vec<Part> pieces;
    usize     start {}, separator {}, end {};

    auto source(usize i) const -> ref<str> {
        if (i < start || i == separator || i >= end) return "shared"_str;
        return i < separator ? "startRange"_str : "endRange"_str;
    }
};

inline auto
date_range(const Locale& locale, const DateTimeOptions& options, Vec<Part> left, Vec<Part> right)
    -> DateRange {
    auto row = patterns::lookup(locale);
    if (! row) row = Some(ref<patterns::Data>::from_ref(table_at(patterns::patterns, 0)));
    auto same = [&](usize i) {
        return left[i].type == right[i].type && left[i].value == right[i].value;
    };
    auto  size = left.len();
    usize prefix {}, suffix {};
    if (size == right.len()) {
        usize first {};
        while (first < size && same(first)) ++first;
        if (first == size) return { rstd::move(left) };
        auto last = size - usize(1);
        while (last > first && same(last)) --last;
        auto clock = [](ref<str> type) {
            return type == "hour"_str || type == "minute"_str || type == "second"_str ||
                   type == "dayPeriod"_str || type == "fractionalSecond"_str;
        };
        if (clock(left[first].type)) {
            while (prefix < first && ! clock(left[prefix].type)) ++prefix;
        } else if (options.month == "short"_str || options.month == "long"_str) {
            bool month = false, year = false;
            for (auto i = first; i <= last; ++i) {
                if (! same(i)) {
                    month |= left[i].type == "month"_str;
                    year |= left[i].type == "year"_str || left[i].type == "era"_str;
                }
            }
            if (! year) {
                auto pattern = month ? row->get().month_range : row->get().day_range;
                auto shared  = [&](ref<str> type) {
                    if (type == "literal"_str) return true;
                    unsigned char key = type == "month"_str ? 'M' : type == "year"_str ? 'y' : 0;
                    if (! key) return false;
                    unsigned runs     = 0;
                    bool     previous = false;
                    for (auto c : pattern.bytes()) {
                        bool current = c.to_primitive() == key;
                        runs += current && ! previous;
                        previous = current;
                    }
                    return runs == 1;
                };
                while (prefix < first && shared(left[prefix].type)) ++prefix;
                while (size - suffix > last + usize(1) &&
                       shared(left[size - suffix - usize(1)].type))
                    ++suffix;
            }
        }
    }
    DateRange range;
    range.start = prefix;
    for (usize i {}; i < size - suffix; ++i) range.pieces.push(rstd::move(left[i]));
    range.separator = range.pieces.len();
    range.pieces.push(Part { "literal"_str, String::make(row->get().range) });
    for (auto i = prefix; i < right.len(); ++i) range.pieces.push(rstd::move(right[i]));
    range.end = range.pieces.len() - suffix;
    return range;
}
} // namespace liintl

export module liintl:duration;
import :table;
import :number;
import :list;
import :locale;
import rstd;
using namespace rstd::prelude;
using namespace rstd::literals;

export namespace liintl
{
struct DurationPart {
    ref<str> type;
    String   value;
    ref<str> unit {};
};

struct DurationFormat {
    ListFormat list;
    String     numbering;
    ref<str>   style { "short"_str };
    ref<str>   units[10] {};
    bool       always[10] {};
    int        fraction { -1 };

    auto numeric(unsigned index) const -> bool {
        return table_at(units, index) == "numeric"_str || table_at(units, index) == "2-digit"_str;
    }
    auto combined_unit() const -> unsigned {
        for (unsigned i = 6; i < 9; ++i)
            if (numeric(i + 1)) return i;
        return 9;
    }
    // Each input is an exact, unsigned decimal. A combined last unit is supplied in nanoseconds.
    auto format(const String (&values)[10], bool negative) const -> Vec<DurationPart> {
        static constexpr ref<str> names[] = { "year"_str,      "month"_str,       "week"_str,
                                              "day"_str,       "hour"_str,        "minute"_str,
                                              "second"_str,    "millisecond"_str, "microsecond"_str,
                                              "nanosecond"_str };
        unsigned                  last    = combined_unit();
        bool                      visible[10] {};
        unsigned                  count = 0;
        bool                      clock = false;
        for (unsigned i = 0; i <= last; ++i) {
            table_at(visible, i) = table_at(always, i) || table_at(values, i).as_str() != "0"_str;
            if (i == 5 && clock && (table_at(always, 6) || table_at(values, 6).as_str() != "0"_str))
                table_at(visible, i) = true;
            if (! table_at(visible, i)) continue;
            if (! clock) ++count;
            clock = numeric(i);
        }
        Vec<DurationPart> result;
        unsigned          index = 0;
        clock                   = false;
        for (unsigned i = 0; i <= last; ++i) {
            if (! table_at(visible, i)) continue;
            NumberOptions options;
            options.numbering = numbering.clone();
            if (numeric(i)) {
                options.grouping = {};
                if (table_at(units, i) == "2-digit"_str) options.digits.min_integer = 2;
            } else {
                options.style        = "unit"_str;
                options.unit         = String::make(table_at(names, i));
                options.unit_display = table_at(units, i);
            }
            String input;
            if (negative && ! index) input.push_ascii('-');
            input.push_str(table_at(values, i).as_str());
            if (i == last && last < 9) {
                options.digits.min_fraction = fraction < 0 ? 0 : fraction;
                options.digits.max_fraction = fraction < 0 ? 9 : fraction;
                options.digits.mode         = "trunc"_str;
                input.push_str(rstd::format("e-{}", (9 - i) * 3));
            }
            if (index) {
                auto join =
                    clock ? list.time_separator() : list.separator(index, count, input.as_str());
                if (! join.is_empty())
                    result.push(DurationPart { "literal"_str, String::make(join) });
            }
            if (! clock) ++index;
            clock      = numeric(i);
            auto parts = format_number(list.locale, options, input);
            for (auto& part : parts)
                result.push(DurationPart { part.type, rstd::move(part.value), table_at(names, i) });
        }
        return result;
    }
};
} // namespace liintl

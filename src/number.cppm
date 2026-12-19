export module liintl:number;
import :table;
import :locale;
import :locale_plural;
import :number_data;
import :locale_data;
import rstd;
using namespace rstd::prelude;
using namespace rstd::literals;

export namespace liintl
{
struct DigitOptions {
    int min_integer { 1 }, min_fraction {}, max_fraction { 3 }, min_significant {},
        max_significant {};
    int      increment { 1 };
    ref<str> mode { "halfExpand"_str }, priority { "auto"_str }, trailing { "auto"_str };
};
struct Decimal {
    String digits;
    int    point {};
    bool   negative {};
    auto   zero() const -> bool {
        for (auto c : digits.as_str().as_bytes())
            if (c != u8('0')) return false;
        return true;
    }
};
struct NumberOptions {
    DigitOptions digits;
    String       numbering, currency, unit;
    ref<str>     style { "decimal"_str }, currency_display { "symbol"_str },
        currency_sign { "standard"_str };
    ref<str> unit_display { "short"_str }, notation { "standard"_str }, compact { "short"_str };
    ref<str> grouping { "auto"_str }, sign { "auto"_str };
};
struct NumberPart {
    ref<str> type;
    String   value;
    ref<str> source { "shared"_str };
};

inline constexpr auto& number_units = number_data::units;
auto                   notation_exponent(const Locale&, ref<str> notation, ref<str> input) -> int;

auto currency_code(ref<str> value) -> Option<String> {
    if (value.len() != usize(3)) return None();
    String code;
    for (auto b : value.as_bytes()) {
        auto c = b.to_primitive();
        if (c >= 'a' && c <= 'z') c -= 'a' - 'A';
        if (c < 'A' || c > 'Z') return None();
        code.push_ascii(u8(c));
    }
    return Some(rstd::move(code));
}

auto valid_unit(ref<str> unit) -> bool {
    auto simple = [](ref<str> name) {
        for (auto candidate : number_units)
            if (name == candidate) return true;
        return false;
    };
    auto pieces = unit.split_once("-per-"_str);
    return pieces ? simple(pieces->get<0>()) && simple(pieces->get<1>()) : simple(unit);
}

auto round_decimal(ref<str> input, const DigitOptions& options, int scale = 0) -> Decimal;
auto supports_number_locale(const Locale& locale) -> bool;
auto currency_digits(ref<str> code) -> int;
auto resolve_numbering(Locale& locale, ref<str> requested) -> String;
auto format_number(const Locale&, const NumberOptions&, ref<str> input) -> Vec<NumberPart>;
auto format_number_range(const Locale&, const NumberOptions&, ref<str> start, ref<str> end)
    -> Vec<NumberPart>;
} // namespace liintl

namespace liintl::numbers
{
using Text = ref<str>;
auto parse(Text source) -> Decimal {
    Decimal result;
    bool    dot {}, exp {}, minus {};
    int     power = 0;
    for (auto b : source.as_bytes()) {
        auto c = b.to_primitive();
        if (c == '-') {
            if (exp)
                minus = true;
            else
                result.negative = true;
        } else if (c == '.')
            dot = true;
        else if (c == 'e' || c == 'E')
            exp = true;
        else if (c >= '0' && c <= '9') {
            if (exp) {
                if (power < 100000000) power = power * 10 + c - '0';
            } else {
                if (! dot) ++result.point;
                if (result.digits.is_empty() && c == '0')
                    --result.point;
                else
                    result.digits.push_ascii(b);
            }
        }
    }
    if (result.digits.is_empty()) {
        result.point = 1;
        result.digits.push_ascii('0');
    } else
        result.point += minus ? -power : power;
    return result;
}

auto increase(Text mode, bool negative, int half, bool odd) -> bool {
    if (mode == "expand"_str || mode == "ceil"_str || mode == "floor"_str || mode == "trunc"_str)
        return mode == "expand"_str || (negative ? mode == "floor"_str : mode == "ceil"_str);
    if (half != 0) return half > 0;
    if (mode == "halfEven"_str) return odd;
    return mode == "halfExpand"_str ||
           (negative ? mode == "halfFloor"_str : mode == "halfCeil"_str);
}

auto round(const Decimal& raw, const DigitOptions& options, int scale) -> Decimal {
    auto point       = raw.zero() ? 1 : raw.point + scale;
    auto significant = options.max_significant > 0;
    if (significant && options.max_fraction >= 0 && options.priority != "auto"_str) {
        auto more   = point - options.max_significant <= -options.max_fraction;
        significant = (options.priority == "morePrecision"_str) == more;
    }
    int  keep      = significant ? options.max_significant : point + options.max_fraction;
    int  increment = significant ? 1 : options.increment;
    auto digits    = raw.digits.as_str().as_bytes();
    int  length    = int(digits.len().to_primitive());
    auto digit     = [&](int i) {
        return i >= 0 && i < length ? int(digits[usize(i)].to_primitive()) - '0' : 0;
    };

    // Work in decimal units of the last retained place. The modular quotient
    // preserves parity even for increments like 25 and arbitrarily large BigInts.
    Vec<int> values;
    int      residue = 0;
    for (int i = 0; i < keep; ++i) {
        int d = digit(i);
        values.push(int(d));
        residue = (residue * 10 + d) % (2 * increment);
    }
    int  rest   = residue % increment;
    bool sticky = false;
    for (int i = keep < 0 ? 0 : keep + 1; i < length; ++i)
        if (digit(i)) {
            sticky = true;
            break;
        }
    int half = (rest * 10 + digit(keep)) * 2 - increment * 10;
    if (half == 0 && sticky) ++half;
    bool discarded = rest || digit(keep) || sticky;
    bool up        = discarded && increase(options.mode, raw.negative, half, residue >= increment);
    int  carry     = (up ? increment : 0) - rest;
    for (int i = keep - 1; i >= 0 && carry; --i) {
        auto n           = values[usize(i)] + carry;
        carry            = n >= 0 ? n / 10 : (n - 9) / 10;
        values[usize(i)] = n - carry * 10;
    }
    String rounded;
    if (carry) rounded = rstd::format("{}", carry);
    for (auto n : values) rounded.push_ascii(u8('0' + n));
    point += int(rounded.len().to_primitive()) - keep;
    int  first = 0;
    auto bytes = rounded.as_str().as_bytes();
    int  last  = int(bytes.len().to_primitive());
    while (last && bytes[usize(last - 1)] == u8('0')) --last;
    while (first < last && bytes[usize(first)] == u8('0')) ++first;
    int minimum = significant ? options.min_significant : point + options.min_fraction;
    if (! last) {
        point   = 1;
        minimum = significant ? options.min_significant : 1 + options.min_fraction;
    }
    if (options.trailing == "stripIfInteger"_str && last <= point) minimum = point;
    if (last < minimum) last = minimum;
    if (last < point) last = point;
    auto begin = point - options.min_integer;
    if (begin > first) begin = first;
    Decimal out { {}, point - begin, raw.negative };
    for (int i = begin; i < last; ++i)
        out.digits.push_ascii(i >= 0 && i < int(bytes.len().to_primitive()) ? bytes[usize(i)]
                                                                            : u8('0'));
    return out;
}
} // namespace liintl::numbers

namespace liintl
{
auto round_decimal(ref<str> input, const DigitOptions& options, int scale) -> Decimal {
    return numbers::round(numbers::parse(input), options, scale);
}
} // namespace liintl

namespace liintl::numbers
{
using namespace number_data;
auto data(const Locale& locale) -> const Data& {
    unsigned result = 0;
    for (unsigned i = 0; i < sizeof(locales) / sizeof(Data); ++i) {
        const auto& row = table_at(locales, i);
        if (row.name == locale.language())
            result = i;
        else if (auto parts = row.name.split_once("-"_str)) {
            if (parts->get<0>() == locale.language() && parts->get<1>() == locale.region())
                return row;
        }
    }
    return table_at(locales, result);
}

auto exponent(const Data& row, Text notation, int magnitude, bool wide) -> int {
    if (notation == "scientific"_str) return magnitude;
    if (notation == "engineering"_str) return magnitude - ((magnitude % 3) + 3) % 3;
    if (notation == "compact"_str && magnitude >= 3)
        return table_at(table_at(row.compact, wide), magnitude > 14 ? 11 : magnitude - 3).exponent;
    return 0;
}
} // namespace liintl::numbers

namespace liintl
{
auto notation_exponent(const Locale& locale, ref<str> notation, ref<str> input) -> int {
    return numbers::exponent(
        numbers::data(locale), notation, numbers::parse(input).point - 1, false);
}
auto supports_number_locale(const Locale& locale) -> bool {
    for (const auto& row : number_data::locales)
        if (row.name == locale.language()) return true;
    return false;
}
auto currency_digits(ref<str> code) -> int {
    for (auto entry : number_data::currencies)
        if (entry.code == code) return entry.digits;
    return 2;
}
auto resolve_numbering(Locale& locale, ref<str> requested) -> String {
    auto nu        = locale.keyword("nu"_str);
    bool supported = ! requested.is_empty() && ! locale_data::digits.lookup(requested).is_empty();
    auto result    = locale.base();
    auto systems   = result.preferences("nu"_str);
    auto name      = systems.is_empty() ? "latn"_str : systems[usize()];
    if (nu && ! locale_data::digits.lookup(*nu).is_empty() && (! supported || requested == *nu)) {
        result.set_keyword("nu"_str, *nu);
        name = *nu;
    } else if (supported)
        name = requested;
    auto output = String::make(name);
    locale      = rstd::move(result);
    return output;
}
} // namespace liintl

namespace liintl::numbers
{
auto lookup(Text key) -> Text {
    unsigned first {}, end = sizeof(entries) / sizeof(entries[0]);
    while (first < end) {
        unsigned mid   = (first + end) / 2;
        auto&    entry = table_at(entries, mid);
        if (entry.key == key) return table_at(strings, entry.index);
        if (entry.key < key)
            first = mid + 1;
        else
            end = mid;
    }
    return {};
}

struct Patterns {
    Text locale;
    Text language;

    auto unit(Text name, Text style, Text category) const -> Text {
        Text locales[] = { locale, language, "root"_str };
        Text forms[]   = { category, "other"_str };
        Text widths[]  = { style, "short"_str };
        for (auto width : widths)
            for (auto tag : locales)
                for (auto form : forms) {
                    auto key   = rstd::format("{}:{}:{}:{}", tag, width, name, form);
                    auto found = lookup(key.as_str());
                    if (! found.is_empty()) return found;
                }
        return {};
    }
    auto unit_pattern(Text name, Text style, Text category) const -> String {
        auto exact = unit(name, style, category);
        if (! exact.is_empty()) return String::make(exact);
        if (auto ratio = name.split_once("-per-"_str)) {
            auto numerator   = unit(ratio->get<0>(), style, category);
            auto denominator = unit(ratio->get<1>(), style, "one"_str);
            if (auto split = denominator.split_once("{0}"_str)) {
                auto text = split->get<1>().trim();
                if (! numerator.is_empty() && ! text.is_empty())
                    return rstd::format("{}/{}", numerator, text);
            }
        }
        auto fallback = String::make("{0} "_str);
        fallback.push_str(name);
        return fallback;
    }
    auto currency(Text code, Text display, Text category) const -> Text {
        if (display == "code"_str) return code;
        bool names     = display == "name"_str;
        Text forms[]   = { names ? category : display, names ? "other"_str : "symbol"_str };
        Text locales[] = { locale, language, "root"_str };
        for (auto form : forms)
            for (auto tag : locales) {
                auto key   = rstd::format("{}:{}:{}", tag, code, form);
                auto found = lookup(key.as_str());
                if (! found.is_empty()) return found;
            }
        return code;
    }
};

struct Writer {
    const Data&          row;
    const NumberOptions& opts;
    Vec<NumberPart>      parts {};
    char32_t             digits[10] {};
    bool                 arabic {};

    explicit Writer(const Data& row, const NumberOptions& options): row(row), opts(options) {
        auto numbering = options.numbering.as_str();
        arabic         = numbering == "arab"_str || numbering == "arabext"_str;
        unsigned i {};
        for (auto cp : locale_data::digits.lookup(numbering).chars())
            table_at(digits, i++) = cp.to_primitive();
    }
    void emit(Text type, Text text) {
        if (! text.is_empty()) parts.push(NumberPart { type, String::make(text) });
    }
    void literal(Text text) { emit("literal"_str, text); }
    void affix(Text type, Text text) {
        Text spaces[] = { " "_str, " "_str, " "_str };
        for (auto space : spaces)
            if (auto rest = text.strip_prefix(space)) {
                literal(space);
                emit(type, *rest);
                return;
            } else if (auto rest = text.strip_suffix(space)) {
                emit(type, *rest);
                literal(space);
                return;
            }
        emit(type, text);
    }
    void numeric(Text type, Text text) {
        if (! table_at(digits, 0)) return emit(type, text);
        String value;
        for (auto c : text.as_bytes()) value.push(table_at(digits, c.to_primitive() - '0'));
        parts.push(NumberPart { type, rstd::move(value) });
    }
    void finite(const Decimal& d, int power, int magnitude, Text plural) {
        auto text    = d.digits.as_str();
        int  minimum = opts.grouping == "min2"_str   ? 2
                       : opts.grouping == "auto"_str ? row.minimum_group
                                                     : 1;
        if (! opts.grouping.is_empty() && d.point >= 3 + minimum) {
            int size = (d.point - 4) % row.secondary_group + 1;
            for (int i = 0; i < d.point;) {
                if (i) emit("group"_str, arabic ? "٬"_str : table_at(strings, row.group));
                numeric("integer"_str, text.get(usize(i), usize(i + size)).unwrap());
                i += size;
                size = d.point - i == 3 ? 3 : row.secondary_group;
            }
        } else
            numeric("integer"_str, text.get(usize(), usize(d.point)).unwrap());
        if (text.len() > usize(d.point)) {
            emit("decimal"_str, arabic ? "٫"_str : table_at(strings, row.decimal));
            numeric("fraction"_str, text.get(usize(d.point), text.len()).unwrap());
        }
        if (opts.notation == "scientific"_str || opts.notation == "engineering"_str) {
            emit("exponentSeparator"_str, table_at(strings, row.exponential));
            if (power < 0) emit("exponentMinusSign"_str, table_at(strings, row.minus));
            auto exp = rstd::format("{}", power < 0 ? -power : power);
            numeric("exponentInteger"_str, exp.as_str());
        } else if (opts.notation == "compact"_str && magnitude >= 3) {
            auto& c = table_at(table_at(row.compact, opts.compact == "long"_str),
                               magnitude > 14 ? 11 : magnitude - 3);
            affix("compact"_str, table_at(strings, plural == "one"_str ? c.single : c.other));
        }
    }
};
} // namespace liintl::numbers

namespace liintl
{
auto format_number(const Locale& locale, const NumberOptions& options, ref<str> input)
    -> Vec<NumberPart> {
    using namespace numbers;
    auto&  row = data(locale);
    Writer out(row, options);
    bool   nan       = input == "NaN"_str;
    bool   infinity  = input == "Infinity"_str || input == "-Infinity"_str;
    auto   raw       = parse(input);
    bool   percent   = options.style == "percent"_str;
    bool   currency  = options.style == "currency"_str;
    int    scale     = percent && ! raw.zero() ? 2 : 0;
    int    magnitude = raw.point + scale - 1;
    bool   wide      = options.compact == "long"_str;
    int    power     = exponent(row, options.notation, magnitude, wide);
    auto   d         = round(raw, options.digits, scale - power);
    if (! d.zero()) {
        int first {};
        for (auto c : d.digits.as_str().as_bytes()) {
            if (c != u8('0')) break;
            ++first;
        }
        magnitude    = d.point + power - first - 1;
        int adjusted = exponent(row, options.notation, magnitude, wide);
        if (adjusted != power) {
            power = adjusted;
            d     = round(raw, options.digits, scale - power);
        }
    }
    auto category =
        nan || infinity
            ? "other"_str
            : plural_name(PluralRules(locale).select(d.digits.as_str(), d.point, power));
    bool zero  = ! infinity && d.zero();
    bool minus = d.negative && options.sign != "never"_str &&
                 (! zero || options.sign == "auto"_str || options.sign == "always"_str);
    bool plus  = ! d.negative &&
                 (options.sign == "always"_str || (options.sign == "exceptZero"_str && ! zero));
    bool name  = options.currency_display == "name"_str;
    bool accounting =
        currency && ! name && row.accounting && minus && options.currency_sign == "accounting"_str;
    Patterns patterns { row.name, locale.language() };
    String   pattern;
    Text     suffix {};
    if (options.style == "unit"_str) {
        pattern = patterns.unit_pattern(options.unit.as_str(), options.unit_display, category);
        if (auto partition = pattern.as_str().split_once("{0}"_str)) {
            out.affix("unit"_str, partition->get<0>());
            suffix = partition->get<1>();
        }
    }
    if (accounting)
        out.literal("("_str);
    else if (minus)
        out.emit("minusSign"_str, table_at(strings, row.minus));
    else if (plus)
        out.emit("plusSign"_str, table_at(strings, row.plus));
    Text symbol {};
    if (currency) {
        symbol = patterns.currency(options.currency.as_str(), options.currency_display, category);
        if (! row.suffix && ! name) {
            out.emit("currency"_str, symbol);
            if (symbol == options.currency.as_str()) out.literal(" "_str);
        }
    }
    if (nan)
        out.emit("nan"_str, table_at(strings, row.nan));
    else if (infinity)
        out.emit("infinity"_str, table_at(strings, row.infinity));
    else
        out.finite(d, power, magnitude, category);
    if (currency && (row.suffix || name)) {
        out.literal(name ? " "_str : " "_str);
        out.emit("currency"_str, symbol);
    }
    if (percent) {
        if (row.space) out.literal(" "_str);
        out.emit("percentSign"_str, table_at(strings, row.percent));
    }
    if (accounting) out.literal(")"_str);
    out.affix("unit"_str, suffix);
    return rstd::move(out.parts);
}

auto format_number_range(const Locale&        locale,
                         const NumberOptions& options,
                         ref<str>             start,
                         ref<str>             end) -> Vec<NumberPart> {
    auto& row   = numbers::data(locale);
    auto  a     = format_number(locale, options, start);
    auto  b     = format_number(locale, options, end);
    auto  equal = [](const NumberPart& x, const NumberPart& y) {
        return x.type == y.type && x.value.as_str() == y.value.as_str();
    };
    usize common {};
    while (common < a.len() && common < b.len() && equal(a[common], b[common])) ++common;
    Vec<NumberPart> out;
    if (common == a.len() && common == b.len()) {
        out.push(NumberPart { "approximatelySign"_str,
                              String::make(table_at(number_data::strings, row.approximate)) });
        for (auto& part : a) out.push(rstd::move(part));
        return out;
    }
    auto is_numeric = [](ref<str> type) {
        return type == "integer"_str || type == "infinity"_str || type == "nan"_str;
    };
    usize prefix {}, suffix {};
    if (common != usize() &&
        (a[usize()].type == "plusSign"_str || a[usize()].type == "minusSign"_str))
        while (prefix < common && ! is_numeric(a[prefix].type)) ++prefix;
    while (suffix + prefix < a.len() && suffix + prefix < b.len()) {
        auto& x = a[a.len() - suffix - usize(1)];
        if ((x.type != "unit"_str && x.type != "literal"_str && x.type != "currency"_str) ||
            ! equal(x, b[b.len() - suffix - usize(1)]))
            break;
        ++suffix;
    }
    bool space = ! is_numeric(b[prefix].type);
    for (usize i {}; i < a.len() - suffix; ++i) {
        if (i >= prefix) a[i].source = "startRange"_str;
        out.push(rstd::move(a[i]));
    }
    auto separator = table_at(number_data::strings, row.range);
    auto text      = space && separator.trim() == separator ? rstd::format(" {} ", separator)
                                                            : String::make(separator);
    out.push(NumberPart { "literal"_str, rstd::move(text) });
    for (usize i = prefix; i < b.len(); ++i) {
        if (i < b.len() - suffix) b[i].source = "endRange"_str;
        out.push(rstd::move(b[i]));
    }
    return out;
}
} // namespace liintl

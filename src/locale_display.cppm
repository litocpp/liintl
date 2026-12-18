export module liintl:locale_display;
import :locale;
import :locale_data;
import :locale_display_data;
import rstd;
using namespace rstd::prelude;
using namespace rstd::literals;

export namespace liintl
{
struct DisplayOptions {
    ref<str> type {};
    ref<str> style { "long"_str };
    ref<str> fallback { "code"_str };
    ref<str> language_display { "dialect"_str };
};

inline auto supports_display_locale(const Locale& locale) -> bool {
    for (auto language : locale_data::display_languages)
        if (language == locale.language()) return true;
    return false;
}
} // namespace liintl

namespace liintl::display
{
using Text = ref<str>;
struct Names {
    Text                  language;
    const DisplayOptions& options;

    auto find(Text kind, Text key, Text suffix = {}) const -> Text {
        if (key.is_empty()) return {};
        auto code = String::make(language);
        code.push_ascii('/');
        code.push_str(kind);
        code.push_str(suffix);
        code.push_ascii('/');
        code.push_str(key);
        return locale_data::display.lookup(code);
    }
    auto lookup(Text kind, Text code) const -> Text {
        if (options.style == "narrow"_str) {
            auto value = find(kind, code, "-narrow"_str);
            if (! value.is_empty()) return value;
        }
        if (options.style != "long"_str) {
            auto value = find(kind, code, "-short"_str);
            if (! value.is_empty()) return value;
        }
        return find(kind, code);
    }
    auto pattern(Text key, Text fallback, Text a, Text b) const -> String {
        auto format = find("pattern"_str, key);
        if (format.is_empty()) format = fallback;
        auto p      = format.split_once("{0}"_str).unwrap();
        auto q      = p.get<1>().split_once("{1}"_str).unwrap();
        auto result = String::make(p.get<0>());
        result.push_str(a);
        result.push_str(q.get<0>());
        result.push_str(b);
        result.push_str(q.get<1>());
        return result;
    }
    auto language_name(const Locale& tag) const -> String {
        auto script = tag.script();
        auto region = tag.region();
        auto name   = lookup("language"_str, tag.language());
        if (options.language_display == "dialect"_str) {
            auto dialect = [&](Text s, Text r) {
                return lookup("language"_str, tags::join(tag.language(), s, r));
            };
            if (! script.is_empty() && ! region.is_empty()) {
                auto both = dialect(script, region);
                if (! both.is_empty()) {
                    name   = both;
                    script = region = {};
                }
            }
            if (! script.is_empty()) {
                auto by_script = dialect(script, {});
                if (! by_script.is_empty()) {
                    name   = by_script;
                    script = {};
                }
            }
            if (! region.is_empty()) {
                auto by_region = dialect({}, region);
                if (! by_region.is_empty()) {
                    name   = by_region;
                    region = {};
                }
            }
        }
        if (name.is_empty()) return {};
        String rest;
        auto   append = [&](Text kind, Text code) {
            if (code.is_empty()) return;
            auto part = lookup(kind, code);
            if (part.is_empty()) part = code;
            rest = rest.is_empty() ? String::make(part)
                                   : pattern("separator"_str, "{0}, {1}"_str, rest, part);
        };
        append("script"_str, script);
        append("region"_str, region);
        tags::Parts variants;
        variants.read(tag.variants());
        for (auto v : variants.tokens) append("variant"_str, v);
        return rest.is_empty() ? String::make(name)
                               : pattern("pattern"_str, "{0} ({1})"_str, name, rest);
    }
};
} // namespace liintl::display

export namespace liintl
{
// None denotes malformed input. An empty result denotes a missing translation with fallback disabled.
auto display_name(const Locale& locale, const DisplayOptions& options, ref<str> code)
    -> Option<String> {
    display::Names names { locale.language(), options };
    auto           type = options.type;
    if (! code.is_ascii()) return None();
    String key;
    if (type == "language"_str) {
        auto tag = Locale::parse(code);
        if (! tag || tag->has_extensions()) return None();
        auto result = names.language_name(*tag);
        if (result.is_empty() && options.fallback == "code"_str) result = tag->base_name();
        return Some(rstd::move(result));
    }
    if (type == "calendar"_str) {
        Locale data;
        if (! data.set_keyword("ca"_str, code)) return None();
        key = String::make(data.keyword("ca"_str).unwrap());
        if (key.is_empty()) key = tags::change_case(code);
    } else if (type == "currency"_str) {
        if (code.len() != usize(3) || ! tags::letters(code)) return None();
        key = tags::change_case(code, 3);
    } else if (type == "script"_str) {
        if (! tags::script(code)) return None();
        key = tags::change_case(code, 1);
    } else if (type == "region"_str) {
        if (! tags::region(code)) return None();
        key = tags::change_case(code, 2);
    } else if (type == "dateTimeField"_str) {
        constexpr ref<str> fields[] = {
            "era"_str,        "year"_str,    "quarter"_str, "month"_str,
            "weekOfYear"_str, "weekday"_str, "day"_str,     "dayPeriod"_str,
            "hour"_str,       "minute"_str,  "second"_str,  "timeZoneName"_str,
        };
        bool valid = false;
        for (auto field : fields) valid |= field == code;
        if (! valid) return None();
        key = String::make(code);
    } else
        return None();
    auto result = names.lookup(type, key);
    if (result.is_empty() && options.fallback == "code"_str) return Some(rstd::move(key));
    return Some(String::make(result));
}
} // namespace liintl

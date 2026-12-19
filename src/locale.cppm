export module liintl:locale;
import :table;
import :locale_data;
import rstd;
using namespace rstd::prelude;
using namespace rstd::literals;

namespace liintl::tags
{
using Text = ref<str>;

bool alpha(u8 c) {
    return (c >= u8('a') && c <= u8('z')) || (c >= u8('A') && c <= u8('Z'));
}
bool digit(u8 c) {
    return c >= u8('0') && c <= u8('9');
}
bool letters(Text s) {
    for (auto c : s.as_bytes())
        if (! alpha(c)) return false;
    return true;
}
bool language(Text s) {
    return s.len() >= usize(2) && s.len() != usize(4) && s.len() <= usize(8) && letters(s);
}
bool script(Text s) {
    return s.len() == usize(4) && letters(s);
}
bool region(Text s) {
    if (s.len() == usize(2)) return letters(s);
    if (s.len() != usize(3)) return false;
    for (auto c : s.as_bytes())
        if (! digit(c)) return false;
    return true;
}
bool variant(Text s) {
    return s.len() > usize(4) || (s.len() == usize(4) && digit(s[usize()]));
}
auto change_case(Text s, unsigned upper = 0) -> String {
    String out;
    for (auto byte : s.as_bytes()) {
        auto c = byte.to_primitive();
        if (upper) {
            --upper;
            if (c >= 'a' && c <= 'z') c -= 32;
        } else if (c >= 'A' && c <= 'Z')
            c += 32;
        out.push_ascii(u8(c));
    }
    return out;
}
void append(String& s, Text t) {
    if (! t.is_empty()) {
        if (! s.is_empty()) s.push_ascii('-');
        s.push_str(t);
    }
}
auto join(Text a, Text b, Text c = {}, Text d = {}) -> String {
    auto out = String::make(a);
    append(out, b);
    append(out, c);
    append(out, d);
    return out;
}
struct Parts {
    Vec<Text> tokens;
    auto      read(Text s, Text sep = "-"_str) -> bool {
        while (! s.is_empty()) {
            auto p    = s.split_once(sep);
            auto part = p ? p->get<0>() : s;
            if (part.is_empty() || part.len() > usize(8)) return false;
            for (auto c : part.as_bytes())
                if (! alpha(c) && ! digit(c)) return false;
            tokens.push(Text(part));
            if (! p) return true;
            s = p->get<1>();
        }
        return false;
    }
    auto peek(usize pos) const -> Text { return pos < tokens.len() ? tokens[pos] : Text {}; }
    auto collect(usize& pos, unsigned minimum) const -> String {
        String result;
        while (peek(pos).len() >= usize(minimum)) append(result, tokens[pos++]);
        return result;
    }
};

auto sorted_insert(Vec<Text>& list, Text value) -> bool {
    usize pos {};
    while (pos < list.len() && list[pos] < value) ++pos;
    if (pos < list.len() && list[pos] == value) return false;
    list.insert(pos, Text(value));
    return true;
}

auto joined(const Vec<Text>& list) -> String {
    String result;
    for (auto value : list) append(result, value);
    return result;
}

struct Keyword {
    String name;
    String value;
};
auto insert(Vec<Keyword>& items, Text name, String value, bool replace = false) -> bool {
    usize pos {};
    while (pos < items.len() && items[pos].name.as_str() < name) ++pos;
    if (pos < items.len() && items[pos].name.as_str() == name) {
        if (replace) items[pos].value = rstd::move(value);
        return replace;
    }
    items.insert(pos, Keyword { String::make(name), rstd::move(value) });
    return true;
}
void add_items(String& result, const Vec<Keyword>& items) {
    for (auto& item : items) {
        append(result, item.name);
        append(result, item.value);
    }
}
auto canonical_type(Text key, Text value, bool boolean = true) -> String {
    auto replacement = locale_data::keyword_alias.lookup(join(key, value));
    if (key == "rg"_str || key == "sd"_str)
        replacement = locale_data::subdivision_alias.lookup(value);
    if (! replacement.is_empty()) value = replacement;
    if (boolean && value == "true"_str) value = {};
    return String::make(value);
}
auto likely(Text language, Text script, Text region) -> Text {
    if (region == "ZZ"_str) region = {};
    if (script == "Zzzz"_str) script = {};
    auto match = locale_data::likely.lookup(join(language, script, region));
    if (match.is_empty() && ! script.is_empty() && ! region.is_empty())
        match = locale_data::likely.lookup(join(language, script));
    if (match.is_empty() && ! region.is_empty())
        match = locale_data::likely.lookup(join(language, region));
    if (match.is_empty()) match = locale_data::likely.lookup(language);
    return match;
}

constexpr Text weekdays[] = { "sun"_str, "mon"_str, "tue"_str, "wed"_str,
                              "thu"_str, "fri"_str, "sat"_str, "sun"_str };
auto           day_number(Text s) -> int {
    for (int i = 1; i <= 7; ++i)
        if (s == table_at(weekdays, i)) return i;
    return 0;
}
} // namespace liintl::tags

export namespace liintl
{
struct WeekInfo {
    int first_day;
    int weekend_start;
    int weekend_end;
};
class Locale {
    using Text = ref<str>;
    String             language_, script_, region_, variants_;
    String             attributes_, private_use_;
    Vec<tags::Keyword> extensions_, keywords_;

    auto read_base(const tags::Parts& parts, usize& pos) -> bool {
        if (! tags::language(parts.peek(pos))) return false;
        language_ = String::make(parts.tokens[pos++]);
        if (tags::script(parts.peek(pos))) script_ = tags::change_case(parts.tokens[pos++], 1);
        if (tags::region(parts.peek(pos))) region_ = tags::change_case(parts.tokens[pos++], 2);
        Vec<Text> variants;
        while (tags::variant(parts.peek(pos)))
            if (! tags::sorted_insert(variants, parts.tokens[pos++])) return false;
        variants_ = tags::joined(variants);
        canonicalize();
        return true;
    }

    auto read_keywords(const tags::Parts& parts, usize& pos) -> bool {
        Vec<Text> attributes;
        while (parts.peek(pos).len() >= usize(3))
            tags::sorted_insert(attributes, parts.tokens[pos++]);
        attributes_ = tags::joined(attributes);
        while (parts.peek(pos).len() == usize(2)) {
            auto name = parts.tokens[pos++];
            if (! tags::alpha(name[usize(1)])) return false;
            auto value = parts.collect(pos, 3);
            tags::insert(keywords_, name, tags::canonical_type(name, value));
        }
        return ! attributes_.is_empty() || ! keywords_.is_empty();
    }

    auto read_transform(const tags::Parts& parts, usize& pos) -> Option<String> {
        String out;
        if (tags::language(parts.peek(pos))) {
            Locale base;
            if (! base.read_base(parts, pos)) return None();
            out = tags::change_case(base.base_name());
        }
        Vec<tags::Keyword> fields;
        while (parts.peek(pos).len() == usize(2)) {
            auto name  = parts.tokens[pos++];
            auto value = parts.collect(pos, 3);
            if (! tags::alpha(name[usize()]) || ! tags::digit(name[usize(1)]) || value.is_empty())
                return None();
            tags::insert(fields, name, tags::canonical_type(name, value, false));
        }
        tags::add_items(out, fields);
        if (out.is_empty()) return None();
        return Some(rstd::move(out));
    }

    auto territory(Text region, const locale_data::Table& table) const -> Text {
        auto result = table.lookup(region);
        return result.is_empty() ? table.lookup("001"_str) : result;
    }

    auto lookup(const locale_data::Table& table) const -> Text {
        auto name = base_name();
        auto key  = name.as_str();
        while (! key.is_empty()) {
            auto value = table.lookup(key);
            if (! value.is_empty()) return value;
            auto split = key.rsplit_once("-"_str);
            if (! split) break;
            key = split->get<0>();
        }
        return table.lookup("root"_str);
    }

public:
    static auto parse(Text tag) -> Option<Locale> {
        if (! tag.is_ascii()) return None();
        auto        lower = tags::change_case(tag);
        tags::Parts parts;
        usize       pos {};
        Locale      result;
        if (! parts.read(lower) || ! result.read_base(parts, pos)) return None();
        while (! parts.peek(pos).is_empty()) {
            auto name = parts.tokens[pos++];
            if (name.len() != usize(1)) return None();
            if (name == "x"_str) {
                result.private_use_ = parts.collect(pos, 1);
                if (result.private_use_.is_empty()) return None();
            } else if (name == "u"_str) {
                if (! result.keywords_.is_empty() || ! result.attributes_.is_empty() ||
                    ! result.read_keywords(parts, pos))
                    return None();
            } else if (name == "t"_str) {
                auto transform = result.read_transform(parts, pos);
                if (! transform || ! tags::insert(result.extensions_, name, rstd::move(*transform)))
                    return None();
            } else {
                auto value = parts.collect(pos, 2);
                if (value.is_empty() || ! tags::insert(result.extensions_, name, rstd::move(value)))
                    return None();
            }
        }
        return Some(rstd::move(result));
    }
    auto language() const -> Text { return language_; }
    auto script() const -> Text { return script_; }
    auto region() const -> Text { return region_; }
    auto variants() const -> Text { return variants_; }
    auto base_name() const -> String { return tags::join(language_, script_, region_, variants_); }
    auto keyword(Text key) const -> Option<Text> {
        for (auto& item : keywords_)
            if (item.name.as_str() == key) return Some(item.value.as_str());
        return None();
    }
    auto base() const -> Locale {
        Locale result;
        result.language_ = language_.clone();
        result.script_   = script_.clone();
        result.region_   = region_.clone();
        result.variants_ = variants_.clone();
        return result;
    }
    auto has_extensions() const -> bool {
        return ! attributes_.is_empty() || ! private_use_.is_empty() || ! extensions_.is_empty() ||
               ! keywords_.is_empty();
    }
    auto clone() const -> Locale {
        auto result         = base();
        result.attributes_  = attributes_.clone();
        result.private_use_ = private_use_.clone();
        for (auto& entry : extensions_)
            tags::insert(result.extensions_, entry.name, entry.value.clone());
        for (auto& entry : keywords_)
            tags::insert(result.keywords_, entry.name, entry.value.clone());
        return result;
    }
    auto to_string() const -> String {
        auto result      = base_name();
        bool pending     = ! attributes_.is_empty() || ! keywords_.is_empty();
        auto add_unicode = [&] {
            tags::append(result, "u"_str);
            tags::append(result, attributes_);
            tags::add_items(result, keywords_);
            pending = false;
        };
        for (auto& ext : extensions_) {
            if (pending && ext.name.as_str() > "u"_str) add_unicode();
            tags::append(result, ext.name);
            tags::append(result, ext.value);
        }
        if (pending) add_unicode();
        if (! private_use_.is_empty()) {
            tags::append(result, "x"_str);
            tags::append(result, private_use_);
        }
        return result;
    }

    auto set_language(Text value) -> bool {
        if (! tags::language(value)) return false;
        language_ = tags::change_case(value);
        return true;
    }
    auto set_script(Text value) -> bool {
        if (! tags::script(value)) return false;
        script_ = tags::change_case(value, 1);
        return true;
    }
    auto set_region(Text value) -> bool {
        if (! tags::region(value)) return false;
        region_ = tags::change_case(value, 2);
        return true;
    }
    auto set_variants(Text value) -> bool {
        if (! value.is_ascii()) return false;
        auto        lower = tags::change_case(value);
        tags::Parts parts;
        if (! parts.read(lower)) return false;
        Vec<Text> variants;
        for (auto v : parts.tokens)
            if (! tags::variant(v) || ! tags::sorted_insert(variants, v)) return false;
        variants_ = tags::joined(variants);
        return true;
    }
    auto set_keyword(Text key, Text value) -> bool {
        if (key.len() != usize(2) || ! tags::alpha(key[usize(1)]) ||
            (! tags::alpha(key[usize()]) && ! tags::digit(key[usize()])) || ! value.is_ascii())
            return false;
        auto k = tags::change_case(key);
        if (k.as_str() == "fw"_str && value.len() == usize(1) && value[usize()] >= u8('0') &&
            value[usize()] <= u8('7'))
            value = table_at(tags::weekdays, value[usize()].to_primitive() - '0');
        tags::Parts parts;
        if (! parts.read(value)) return false;
        for (auto v : parts.tokens)
            if (v.len() < usize(3)) return false;
        return tags::insert(keywords_, k, tags::canonical_type(k, tags::change_case(value)), true);
    }

    void remove_keyword(Text key) {
        for (usize i {}; i < keywords_.len(); ++i) {
            if (keywords_[i].name.as_str() == key) {
                (void)keywords_.remove(i);
                break;
            }
        }
    }

    template<class Supports>
    auto match(Supports supports) const -> Option<Locale> {
        auto candidate         = clone();
        candidate.private_use_ = {};
        candidate.extensions_.clear();
        candidate.attributes_ = {};
        while (! supports(candidate)) {
            if (! candidate.variants_.is_empty()) {
                auto last = candidate.variants_.as_str().rfind("-"_str);
                candidate.variants_.truncate(last ? *last : usize());
            } else if (! candidate.region_.is_empty())
                candidate.region_ = {};
            else if (! candidate.script_.is_empty())
                candidate.script_ = {};
            else
                return None();
        }
        return Some(rstd::move(candidate));
    }

    void canonicalize();
    auto maximize() const -> Locale;
    auto minimize() const -> Locale;
    auto effective_region() const -> String;
    auto week_info() const -> WeekInfo;
    auto direction() const -> Text;
    auto preferences(Text key) const -> Vec<Text>;
};
} // namespace liintl

namespace liintl
{
void Locale::canonicalize() {
    auto substitute = [&](Text value, bool consume_region) {
        tags::Parts replacement;
        if (! replacement.read(value)) return;
        usize pos {};
        auto  lang = replacement.tokens[pos++];
        if (lang != "und"_str) language_ = String::make(lang);
        if (consume_region) region_ = {};
        while (! replacement.peek(pos).is_empty()) {
            auto next = replacement.tokens[pos++];
            if (tags::script(next) && script_.is_empty()) script_ = String::make(next);
            if (tags::region(next) && region_.is_empty()) region_ = String::make(next);
        }
    };
    if (! region_.is_empty())
        substitute(locale_data::language_alias.lookup(tags::join(language_, region_)), true);
    if (! variants_.is_empty()) {
        tags::Parts values;
        values.read(variants_);
        Vec<Text> variants;
        bool      pair = false;
        for (auto v : values.tokens) pair |= v == "heploc"_str;
        for (auto v : values.tokens) {
            if (pair && v == "hepburn"_str) continue;
            auto alias = locale_data::language_alias.lookup(tags::join(language_, v));
            if (alias.is_empty())
                alias = locale_data::language_alias.lookup(tags::join("und"_str, v));
            if (! alias.is_empty()) {
                substitute(alias, false);
                continue;
            }
            auto next = locale_data::variant_alias.lookup(v);
            tags::sorted_insert(variants, next.is_empty() ? v : next);
        }
        variants_ = tags::joined(variants);
    }
    substitute(locale_data::language_alias.lookup(language_), false);
    auto script = locale_data::script_alias.lookup(script_);
    if (! script.is_empty()) script_ = String::make(script);
    auto regions = locale_data::territory_alias.lookup(region_);
    if (! regions.is_empty()) {
        tags::Parts choices, likely;
        choices.read(regions, " "_str);
        region_ = String::make(choices.peek(usize()));
        if (choices.tokens.len() > usize(1) && likely.read(tags::likely(language_, script_, {}))) {
            for (auto item : choices.tokens)
                if (item == likely.tokens[usize(2)]) region_ = String::make(item);
        }
    }
}
auto Locale::maximize() const -> Locale {
    auto        out = clone();
    tags::Parts parts;
    if (parts.read(tags::likely(language_, script_, region_))) {
        auto language = parts.tokens[usize()];
        auto script   = parts.tokens[usize(1)];
        auto region   = parts.tokens[usize(2)];
        if (language_.as_str() == "und"_str) out.language_ = String::make(language);
        if (script_.is_empty() || script_.as_str() == "Zzzz"_str)
            out.script_ = String::make(script);
        if (region_.is_empty() || region_.as_str() == "ZZ"_str) out.region_ = String::make(region);
    }
    return out;
}
auto Locale::minimize() const -> Locale {
    auto out   = maximize();
    auto full  = tags::join(out.language_, out.script_, out.region_);
    auto match = [&](Text script, Text region) {
        auto        likely = tags::likely(out.language_, script, region);
        tags::Parts parts;
        if (! parts.read(likely)) return false;
        if (script.is_empty()) script = parts.tokens[usize(1)];
        if (region.is_empty()) region = parts.tokens[usize(2)];
        return full.as_str() == tags::join(out.language_, script, region).as_str();
    };
    if (match({}, {})) {
        out.region_ = {};
        out.script_ = {};
    } else if (match({}, out.region_))
        out.script_ = {};
    else if (match(out.script_, {}))
        out.region_ = {};
    return out;
}

auto Locale::effective_region() const -> String {
    auto subdivision = [&](Text key) -> String {
        auto value = keyword(key);
        if (! value || value->len() < usize(3)) return {};
        auto len = usize(tags::digit((*value)[usize()]) ? 3 : 2);
        if (value->len() <= len) return {};
        auto region = value->get(usize(), len).unwrap();
        return tags::region(region) ? tags::change_case(region, 2) : String {};
    };
    auto override = subdivision("rg"_str);
    if (! override.is_empty()) return override;
    if (! region_.is_empty()) return region_.clone();
    auto sub = subdivision("sd"_str);
    if (! sub.is_empty()) return sub;
    auto maximal = maximize();
    if (! maximal.region_.is_empty()) return rstd::move(maximal.region_);
    return String::make("001"_str);
}
auto Locale::week_info() const -> WeekInfo {
    auto region = effective_region();
    auto fw     = keyword("fw"_str);
    auto first  = fw ? tags::day_number(*fw) : 0;
    return { first ? first : tags::day_number(territory(region, locale_data::firstDay)),
             tags::day_number(territory(region, locale_data::weekendStart)),
             tags::day_number(territory(region, locale_data::weekendEnd)) };
}
auto Locale::direction() const -> Text {
    if (script_.is_empty()) return locale_data::directions.lookup(maximize().script());
    return locale_data::directions.lookup(script_);
}
auto Locale::preferences(Text key) const -> Vec<Text> {
    Vec<Text> result;
    if (auto value = keyword(key)) {
        result.push(Text(*value));
        return result;
    }
    Text values;
    if (key == "co"_str)
        values = lookup(locale_data::collations);
    else if (key == "nu"_str)
        values = lookup(locale_data::numbering);
    else if (key == "ca"_str)
        values = territory(effective_region(), locale_data::calendars);
    else if (key == "hc"_str) {
        auto region = effective_region();
        values      = locale_data::hour_cycles.lookup(tags::join(language_, region));
        if (values.is_empty()) values = territory(region, locale_data::hour_cycles);
    }
    while (! values.is_empty()) {
        auto parts = values.split_once(" "_str);
        result.push(Text(parts ? parts->get<0>() : values));
        if (! parts) break;
        values = parts->get<1>();
    }
    return result;
}
} // namespace liintl

export namespace liintl
{
inline auto supports_segmenter_locale(const Locale& locale) -> bool {
    return ! tags::likely(locale.language(), locale.script(), locale.region()).is_empty();
}

using locale_data::currency_codes;
using locale_data::numbering_systems;
using locale_data::collation_types;
} // namespace liintl

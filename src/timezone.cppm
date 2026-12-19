export module liintl:timezone;
import :table;
import :timezone_data;
import rstd;
using namespace rstd::prelude;

namespace liintl::tzdb
{
using Seconds           = rstd::int64_t;
constexpr Seconds day   = 86400;
constexpr Seconds cycle = 146097 * day;

auto rule_time(const Rule& rule, i32 year) -> Seconds {
    using namespace rstd::time;
    auto first = [&](int month) {
        return days_from_calendar_date(year, Month::from_number(u8(month)).unwrap(), u8(1))
            .unwrap()
            .to_primitive();
    };
    auto start = first(rule.month);
    auto date  = start + (rule.weekday + 7 - (start + 4) % 7) % 7 + 7 * (rule.week - 1);
    if (rule.week == 5 && date >= first(rule.month + 1)) date -= 7;
    return date * day + rule.utc_time;
}

struct Interval {
    int             offset;
    Option<Seconds> start, end;
};

auto interval(const Zone& zone, Seconds t) -> Interval {
    auto lo = zone.start, hi = lo + zone.length;
    while (lo < hi) {
        auto mid = lo + (hi - lo) / 2;
        if (table_at(transitions, mid) <= t)
            lo = mid + 1;
        else
            hi = mid;
    }
    if (lo < zone.start + zone.length || ! zone.recurrence) {
        Interval result { zone.initial, None(), None() };
        if (lo > zone.start) {
            result.start  = Some(Seconds(table_at(transitions, lo - 1)));
            result.offset = table_at(offsets, lo - 1);
        }
        if (lo < zone.start + zone.length) result.end = Some(Seconds(table_at(transitions, lo)));
        return result;
    }

    // Evaluate the POSIX tail in a single Gregorian cycle to avoid overflowing years.
    auto&   rules  = table_at(cycles, zone.recurrence - 1);
    auto    local  = t % cycle;
    auto    year   = rstd::time::calendar_date_from_days(i64(local / day)).unwrap().year;
    auto    a      = rule_time(rules.start, year);
    auto    b      = rule_time(rules.end, year);
    auto&   first  = a < b ? rules.start : rules.end;
    auto&   last   = a < b ? rules.end : rules.start;
    Seconds begin  = a < b ? a : b;
    Seconds end    = a < b ? b : a;
    int     offset = first.offset;
    if (local < begin) {
        end    = begin;
        begin  = rule_time(last, year - i32(1));
        offset = last.offset;
    } else if (local >= end) {
        begin  = end;
        end    = rule_time(first, year + i32(1));
        offset = last.offset;
    }
    auto from = (t - local) + begin;
    if (from < table_at(transitions, lo - 1)) {
        from   = table_at(transitions, lo - 1);
        offset = table_at(offsets, lo - 1);
    }
    Interval result { offset, Some(from), None() };
    if (t <= i64::MAX.to_primitive() - (end - local)) result.end = Some(t + (end - local));
    return result;
}

template<class Unit>
auto compare_name(slice<Unit> input, ref<str> key) -> int {
    auto fold = [](unsigned ch) {
        return ch >= 'A' && ch <= 'Z' ? ch + 32 : ch;
    };
    auto bytes = key.as_bytes();
    for (usize i {}; i < bytes.len(); ++i) {
        if (i == input.len()) return -1;
        auto a = fold(input[i].to_primitive()), b = fold(bytes[i].to_primitive());
        if (a != b) return a < b ? -1 : 1;
    }
    return input.len() == bytes.len() ? 0 : 1;
}
} // namespace liintl::tzdb

export namespace liintl
{
inline auto time_zone_version() -> ref<str> {
    return tzdb::version;
}
inline auto primary_time_zones() -> slice<ref<str>> {
    return slice<ref<str>>::from_array(tzdb::primary);
}

struct LocalOffsets {
    enum class Kind
    {
        Unique,
        Overlap,
        Gap
    };
    Kind          kind;
    int           before, after;
    rstd::int64_t transition {};
};

class TimeZoneId {
    unsigned index_ = tzdb::utc;
    explicit TimeZoneId(unsigned i): index_(i) {}

    template<class Unit>
    static auto lookup(slice<Unit> input) -> Option<TimeZoneId> {
        unsigned lo = 0, hi = sizeof(tzdb::names) / sizeof(*tzdb::names);
        while (lo < hi) {
            auto mid   = lo + (hi - lo) / 2;
            auto order = tzdb::compare_name(input, table_at(tzdb::names, mid).identifier);
            if (! order) return Some(TimeZoneId(mid));
            if (order > 0)
                lo = mid + 1;
            else
                hi = mid;
        }
        return None();
    }
    auto interval(rstd::int64_t t) const -> tzdb::Interval {
        return tzdb::interval(table_at(tzdb::zones, table_at(tzdb::names, index_).zone), t);
    }

public:
    TimeZoneId() = default;
    static auto parse(ref<str> name) -> Option<TimeZoneId> { return lookup(name.as_bytes()); }
    static auto parse(slice<u16> name) -> Option<TimeZoneId> { return lookup(name); }
    auto        name() const -> ref<str> { return table_at(tzdb::names, index_).identifier; }
    auto        region() const -> ref<str> { return table_at(tzdb::names, index_).region; }
    auto        primary_name() const -> ref<str> {
        return table_at(tzdb::names, table_at(tzdb::names, index_).primary).identifier;
    }
    auto operator==(TimeZoneId other) const -> bool {
        return table_at(tzdb::names, index_).primary == table_at(tzdb::names, other.index_).primary;
    }
    auto offset_at(rstd::int64_t epoch_seconds) const -> int {
        return interval(epoch_seconds).offset;
    }
    auto next_transition(rstd::int64_t epoch_seconds) const -> Option<rstd::int64_t> {
        return interval(epoch_seconds).end;
    }
    auto previous_transition(rstd::int64_t epoch_seconds) const -> Option<rstd::int64_t> {
        if (epoch_seconds == i64::MIN.to_primitive()) return None();
        return interval(epoch_seconds - 1).start;
    }
    auto local_offsets(rstd::int64_t local_seconds) const -> LocalOffsets {
        // Generation verifies that at most one offset change fits this search window.
        auto left = interval(local_seconds < i64::MIN.to_primitive() + tzdb::day
                                 ? i64::MIN.to_primitive()
                                 : local_seconds - tzdb::day);
        if (! left.end) return { LocalOffsets::Kind::Unique, left.offset, left.offset };
        auto t = *left.end;
        if (local_seconds <= i64::MAX.to_primitive() - tzdb::day && t > local_seconds + tzdb::day)
            return { LocalOffsets::Kind::Unique, left.offset, left.offset };
        auto before = left.offset, after = offset_at(t);
        auto relative = local_seconds - t;
        if (relative < before && relative < after)
            return { LocalOffsets::Kind::Unique, before, before };
        if (relative >= before && relative >= after)
            return { LocalOffsets::Kind::Unique, after, after };
        return {
            before > after ? LocalOffsets::Kind::Overlap : LocalOffsets::Kind::Gap, before, after, t
        };
    }
};
} // namespace liintl

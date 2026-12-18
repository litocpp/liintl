export module liintl:difference;
import :calendar;
import rstd;
using namespace rstd::prelude;

export namespace liintl
{
struct DateDifference {
    rstd::int64_t years {}, months {}, days {};
};

inline auto date_difference(CalendarId id, rstd::int64_t from, rstd::int64_t to, bool use_years)
    -> Option<DateDifference> {
    if (from == to) return Some(DateDifference {});
    auto a = fields(id, from), b = fields(id, to);
    auto direction = to > from ? 1 : -1;
    bool past_day  = direction > 0 ? a.day > b.day : a.day < b.day;
    auto past      = [&](unsigned month, unsigned last) {
        if (month != last) return direction > 0 ? month > last : month < last;
        return past_day;
    };
    DateDifference result;
    auto           base = from;
    if (use_years && a.year != b.year) {
        result.years = b.year - a.year;
        // Check the original leap month and day before constraining the anniversary.
        auto ordinal = month_from_code(id, b.year, a.code, true);
        if (! ordinal) return None();
        if (past(a.code.number * 2 + a.code.leap, b.code.number * 2 + b.code.leap) ||
            past(*ordinal, b.month))
            result.years -= direction;
        auto anniversary = add_months(id, from, result.years, 0, true);
        if (! anniversary) return None();
        base = *anniversary;
    }
    result.months = month_distance(id, base, to);
    if (result.months && past_day) result.months -= direction;
    auto anchor = add_months(id, from, result.years, result.months, true);
    if (! anchor) return None();
    result.days = to - *anchor;
    return Some(result);
}
} // namespace liintl

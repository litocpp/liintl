export module liintl:casing;
import :locale;
import liunicode;
import rstd;
using namespace rstd::prelude;
using namespace rstd::literals;

namespace liintl
{
auto soft_dotted() -> liunicode::Property {
    constexpr u16 key[] = { u16('S'), u16('o'), u16('f'), u16('t'), u16('_'), u16('D'),
                            u16('o'), u16('t'), u16('t'), u16('e'), u16('d') };
    return liunicode::property(liunicode::PropertyGroup::Binary, slice<u16>::from_array(key))
        .unwrap();
}

auto following_above(slice<unsigned> points, usize index) -> unsigned {
    while (++index < points.len()) {
        auto cp  = points[index];
        auto ccc = liunicode::combining_class(cp);
        if (! ccc) break;
        if (ccc == 230) return cp;
    }
    return 0;
}
} // namespace liintl

export namespace liintl
{
auto locale_case(const Locale& locale, slice<unsigned> points, liunicode::Case mode)
    -> Result<Vec<unsigned>, liunicode::Error> {
    auto language   = locale.language();
    bool lithuanian = language == "lt"_str;
    bool turkic     = language == "tr"_str || language == "az"_str;
    if (! lithuanian && ! turkic) return liunicode::convert_case(points, mode);

    // The language-specific substitutions preserve cased letters and only
    // add/remove case-ignorable marks, so final sigma remains context-correct.
    bool          lower = mode == liunicode::Case::Lower;
    auto          soft  = lithuanian && ! lower ? soft_dotted() : liunicode::Property {};
    Vec<unsigned> adjusted;
    unsigned      previous {};
    for (usize i {}; i < points.len(); ++i) {
        auto cp     = points[i];
        auto ccc    = liunicode::combining_class(cp);
        auto before = previous;
        if (! ccc || ccc == 230) previous = cp;
        if (turkic) {
            if (lower && cp == 0x0307 && before == 'I') continue;
            if (lower && cp == 'I' && following_above(points, i) != 0x0307)
                cp = 0x0131;
            else if (lower && cp == 0x0130)
                cp = 'i';
            else if (! lower && cp == 'i')
                cp = 0x0130;
        } else if (lower) {
            if ((cp == 'I' || cp == 'J' || cp == 0x012e) && following_above(points, i)) {
                adjusted.push(unsigned(cp));
                cp = 0x0307;
            } else if (cp == 0x00cc || cp == 0x00cd || cp == 0x0128) {
                adjusted.push(unsigned('i'));
                adjusted.push(0x0307u);
                cp = cp == 0x00cc ? 0x0300 : cp == 0x00cd ? 0x0301 : 0x0303;
            }
        } else if (cp == 0x0307 && soft.contains(before))
            continue;
        adjusted.push(unsigned(cp));
    }
    return liunicode::convert_case(adjusted.as_slice(), mode);
}
} // namespace liintl

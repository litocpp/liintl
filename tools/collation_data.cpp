// Build with a host C++17 compiler and ICU4C 78.3 (-licui18n -licuuc).
#include <unicode/normalizer2.h>
#include <unicode/ucol.h>
#include <unicode/ucoleitr.h>
#include <unicode/usetiter.h>
#include <algorithm>
#include <iostream>
#include <map>
#include <memory>
#include <stdexcept>
#include <vector>

using namespace icu;
using namespace std;
namespace
{
UErrorCode status;
void       check() {
    if (U_FAILURE(status)) throw runtime_error(u_errorName(status));
}

using Text       = vector<unsigned>;
using Weights    = vector<unsigned>;
using Dictionary = map<Text, Weights>;

struct Collation {
    unique_ptr<UCollator, decltype(&ucol_close)>                  collator;
    unique_ptr<UCollationElements, decltype(&ucol_closeElements)> iter;
    const Normalizer2*                                            nfd;
    Dictionary                                                    entries;

    explicit Collation(const char* name)
        : collator(ucol_open(name, &status), ucol_close),
          iter(ucol_openElements(collator.get(), nullptr, 0, &status), ucol_closeElements),
          nfd(Normalizer2::getNFDInstance(status)) {
        check();
    }

    auto weights(const UnicodeString& s) -> Weights {
        ucol_setText(iter.get(), s.getBuffer(), s.length(), &status);
        Weights elements;
        for (;;) {
            int ce = ucol_next(iter.get(), &status);
            if (ce == UCOL_NULLORDER) break;
            elements.push_back(unsigned(ce));
        }
        check();
        if (elements.empty()) elements.push_back(0);
        return elements;
    }

    void add(const UnicodeString& s, Collation* base) {
        UnicodeString normalized;
        nfd->normalize(s, normalized, status);
        if (base && normalized.char32At(0) >= 0x1100 && normalized.char32At(0) <= 0x11ff) return;
        auto w = weights(normalized);
        if (base && base->weights(normalized) == w) return;
        Text key;
        for (int i = 0; i < normalized.length();) {
            auto cp = normalized.char32At(i);
            key.push_back(cp);
            i += U16_LENGTH(cp);
        }
        entries.emplace(move(key), move(w));
    }

    void populate(Collation* base) {
        UnicodeSet set;
        if (! base) {
            for (int cp = 0; cp <= 0x10ffff; ++cp) {
                auto cat = u_charType(cp);
                if (cat == U_UNASSIGNED || cat == U_PRIVATE_USE_CHAR || cat == U_SURROGATE ||
                    u_hasBinaryProperty(cp, UCHAR_UNIFIED_IDEOGRAPH) ||
                    u_getIntPropertyValue(cp, UCHAR_NFD_QUICK_CHECK) == UNORM_NO)
                    continue;
                add(UnicodeString(cp), nullptr);
            }
            ucol_getContractionsAndExpansions(
                collator.get(), set.toUSet(), nullptr, false, &status);
        } else {
            unique_ptr<USet, decltype(&uset_close)> tailored(
                ucol_getTailoredSet(collator.get(), &status), uset_close);
            check();
            set = *UnicodeSet::fromUSet(tailored.get());
        }
        check();
        for (UnicodeSetIterator it(set); it.next();) add(it.getString(), base);
    }
};

struct Row {
    unsigned first, end, value;
    unsigned step {}, count {};
};
struct Match {
    unsigned prefix, offset, length, weights, count;
};
struct Table {
    string name;
    size_t first, last, begin_match, end_match;
};
vector<Table>                   tables;
vector<Row>                     rows;
vector<Match>                   matches;
vector<unsigned>                sequences;
map<vector<unsigned>, unsigned> spans;

auto intern(const vector<unsigned>& items) {
    auto [it, added] = spans.emplace(items, sequences.size());
    if (added) sequences.insert(sequences.end(), items.begin(), items.end());
    return it->second;
}

void encode(const char* name, const Dictionary& dict) {
    auto first = rows.size(), begin_match = matches.size();
    for (auto& [key, w] : dict) {
        unsigned cp = key.front();
        if (key.size() > 1) {
            matches.push_back(
                { cp, intern(key), unsigned(key.size()), intern(w), unsigned(w.size()) });
            continue;
        }
        // Most non-Latin elements are a primary split over two consecutive words.
        bool     split = w.size() == 2 && (w[0] & 0xffff) == 0x0505 && (w[1] & 0xffff) == 0xc0;
        unsigned value = split ? (w[0] & 0xffff0000) | (w[1] >> 16) : w.front();
        if (! split && w.size() != 1) {
            rows.push_back({ cp, cp, intern(w), 0, unsigned(w.size()) });
            continue;
        }
        if (rows.size() > first) {
            auto& back = rows.back();
            if (back.count == unsigned(split) && cp == back.end + 1) {
                if (back.first == back.end) back.step = value - back.value;
                if (back.value + back.step * (cp - back.first) == value) {
                    back.end = cp;
                    continue;
                }
            }
        }
        rows.push_back({ cp, cp, value, 0, unsigned(split) });
    }
    tables.push_back({ name, first, rows.size(), begin_match, matches.size() });
}
} // namespace

int main() {
    if (string(U_ICU_VERSION) != "78.3") throw runtime_error("expected ICU 78.3");
    Collation root("root");
    root.populate(nullptr);
    encode("root", root.entries);
    for (auto name : { "de-u-co-phonebk",
                       "de-u-co-search",
                       "en-u-co-emoji",
                       "en-u-co-eor",
                       "es",
                       "es-u-co-trad",
                       "da",
                       "sv",
                       "tr",
                       "pl",
                       "cs",
                       "ja",
                       "th" }) {
        Collation tailored(name);
        tailored.populate(&root);
        encode(name, tailored.entries);
    }
    cout << R"(// Generated by tools/collation_data.cpp from ICU4C 78.3. See LICENSE.unicode.
// clang-format off
module liintl:collation_data;
import rstd;
using namespace rstd::prelude;
using namespace rstd::literals;
namespace liintl::collation_data {
struct Row { unsigned first, last, base, step, count; };
struct Match { unsigned prefix, offset, length, weights, count; };
struct Table { ref<str> name; unsigned first, last, begin_match, end_match; };
constexpr Table tables[] = {
)";
    for (auto& t : tables)
        cout << "    {\"" << t.name << "\"_str," << t.first << "," << t.last << "," << t.begin_match
             << "," << t.end_match << "},\n";
    cout << "};\nconstexpr unsigned variable_top = "
         << (ucol_getVariableTop(root.collator.get(), &status) >> 16)
         << ";\nconstexpr unsigned zero_weight = " << (root.entries.at({ '0' })[0] >> 16)
         << ";\nconstexpr unsigned zero_digits[] = {\n";
    for (int cp = 0; cp <= 0x10ffff; ++cp)
        if (u_charDigitValue(cp) == 0) cout << "    " << cp << ",\n";
    cout << "};\nconstexpr Row rows[] = {\n";
    for (auto& r : rows)
        cout << "    {" << r.first << "," << r.end << "," << r.value << "u," << r.step << "u,"
             << r.count << "},\n";
    cout << "};\nconstexpr Match matches[] = {\n";
    for (auto& m : matches)
        cout << "    {" << m.prefix << "," << m.offset << "," << m.length << "," << m.weights << ","
             << m.count << "},\n";
    cout << "};\nconstexpr unsigned sequences[] = {\n";
    unsigned column {};
    for (auto value : sequences) {
        if (column) cout << (column % 6 ? " " : "\n");
        cout << value << "u,";
        ++column;
    }
    cout << "\n};\n}\n";
}

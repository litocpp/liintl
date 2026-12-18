"""Extract list separators and date range patterns from ICU 78 resource sources."""
import argparse
import json
from pathlib import Path
from number_data import LOCALES, resource

def literal(text):
    return json.dumps(text, ensure_ascii=False) + '_str'

def generate(icu):
    labels = LOCALES + 'da fi ca cs el id tr vi lt he_IL zh_Hans zh_Hant_HK'.split()
    print("""// Generated from ICU 78 by tools/pattern_data.py. Unicode-3.0.
// clang-format off
module liintl:patterns;
import rstd;
using namespace rstd::prelude;
using namespace rstd::literals;
namespace liintl::patterns {
struct Data {
    ref<str> language, region;
    ref<str> separators[9][4];
    ref<str> time, range, day_range, month_range;
};
inline constexpr Data patterns[] = {""")
    for name in labels:
        chunks = name.split('_')
        values = {}
        for loc in ['root', chunks[0], name]:
            values.update(resource(icu/'locales'/f'{loc}.txt'))
        print('    {' + literal(chunks[0]) + ', ' + literal(chunks[-1] if len(chunks)>1 else '') + ', {')
        for kind in ['standard', 'or', 'unit']:
            for width in ['', '-short', '-narrow']:
                row = []
                for key in ['2','start','middle','end']:
                    pattern = next((values['listPattern', k, key] for k in (kind+width, kind, 'standard')
                                    if ('listPattern',k,key) in values), '{0}, {1}')
                    if not pattern.startswith('{0}') or not pattern.endswith('{1}'):
                        raise ValueError((name, pattern))
                    row.append(literal(pattern[3:-3]))
                print('        {'+', '.join(row)+'},')
        prefix = ('calendar','gregorian','intervalFormats')
        sep = values.get(prefix+('fallback',),'{0} – {1}')
        time = values.get(('NumberElements','latn','symbols','timeSeparator'),':')
        patterns = [time,sep[3:-3],values.get(prefix+('yMMMd','d'),''),values.get(prefix+('yMMMd','M'),'')]
        print('    }, '+', '.join(map(literal, patterns))+'},')
    print('};\n}')

if __name__ == '__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('icu',type=Path)
    generate(parser.parse_args().icu)

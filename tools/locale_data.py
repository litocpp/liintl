"""Generate static locale data from CLDR release-48-2/common and ICU 78 source/data."""
import argparse
from collections import defaultdict
from pathlib import Path
import re
import xml.etree.ElementTree as ET


def currency_codes(data):
    return sorted({row.get('iso4217') for row in data.findall('.//region/currency')
                   if not row.get('to') and row.get('tender') != 'false'})


def write_table(out, name, table):
    lines = [f'{k}={v}' for k,v in sorted(table.items())]
    assert all('"' not in x and '\\' not in x for x in lines)
    offsets = []
    print(f'inline constexpr ref<str> {name}_bytes[] = {{', file=out)
    for start in range(0, len(lines), 256):
        block = lines[start:start+256]
        offset = 0
        for i in range(0, len(block), 5):
            line = ''.join(block[i:i+5])
            print(f'    "{line}"' + ('_str,' if i+5 >= len(block) else ''), file=out)
        for line in block:
            end = offset + len(line.encode())
            offsets.extend([offset, end])
            offset = end
    print('};', file=out)
    print(f'inline constexpr unsigned short {name}_offsets[] = {{', file=out)
    for i in range(0, len(offsets), 15):
        print('    '+', '.join(map(str, offsets[i:i+15]))+',', file=out)
    print(f'}};\ninline constexpr Table {name}{{{name}_bytes, {name}_offsets, {len(lines)}}};', file=out)


def generate(common, icu, output):
    def supplemental(name):
        return ET.parse(common / 'supplemental' / f'{name}.xml')

    tables = defaultdict(dict)
    metadata = supplemental('supplementalMetadata')
    for kind in ['language', 'script', 'territory', 'variant', 'subdivision']:
        for alias in metadata.findall(f'.//{kind}Alias'):
            key = alias.get('type').replace('_', '-')
            value = alias.get('replacement').replace('_', '-')
            if kind == 'subdivision':
                value = value.split()[0].lower()
                if len(value) == 2:
                    value += 'zzzz'
            tables[kind + '_alias'][key] = value
    for pair in supplemental('likelySubtags').findall('.//likelySubtag'):
        tables['likely'][pair.get('from').replace('_', '-')] = pair.get('to').replace('_', '-')

    for source in ['calendar', 'collation', 'measure', 'number', 'timezone', 'transform']:
        for key in ET.parse(common / 'bcp47' / f'{source}.xml').findall('.//key'):
            for entry in key.findall('type'):
                for alias in [entry.get('name'), *entry.get('alias', '').split()]:
                    name = entry.get('preferred', entry.get('name'))
                    if alias != name:
                        tables['keyword_alias'][key.get('name') + '-' + alias.lower()] = name

    for line in (common / 'properties/scriptMetadata.txt').read_text().splitlines():
        record = line.split('#', 1)[0]
        if record.strip():
            values = [s.strip() for s in record.split(';')]
            if values[6] in ('YES', 'NO'):
                tables['directions'][values[0]] = 'rtl' if values[6] == 'YES' else 'ltr'

    data = supplemental('supplementalData')
    for row in data.findall('.//calendarPreference'):
        for region in row.get('territories').split():
            tables['calendars'][region] = row.get('ordering').replace('gregorian', 'gregory')
    for row in data.findall('.//hours'):
        for key in row.get('regions').split():
            tables['hour_cycles'][key.replace('_', '-')] = dict(H='h23', h='h12', K='h11', k='h24')[row.get('preferred')]
    for field in ['firstDay', 'weekendStart', 'weekendEnd']:
        for row in data.findall(f'.//{field}'):
            if not row.get('alt'):
                for key in row.get('territories').split():
                    tables[field][key] = row.get('day')

    for path in sorted((icu / 'locales').glob('*.txt')):
        text = path.read_text(encoding='utf-8-sig')
        key = path.stem.replace('_', '-')
        match = re.search(r'^    NumberElements\{\n(.*?)^    \}', text, re.M | re.S)
        if match:
            default = re.search(r'^        default\{"(\w+)"\}', match[1], re.M)
            if default:
                tables['numbering'][key] = default[1]
    collations = {}
    for path in sorted((icu / 'coll').glob('*.txt')):
        names = set(re.findall(r'^        (\w+)\{\s*$', path.read_text(), re.M))
        names -= {'search', 'standard'}
        if names:
            collations[path.stem.replace('_', '-')] = {
                tables['keyword_alias'].get('co-' + name, name) for name in names
            }
    for key, names in collations.items():
        tables['collations'][key] = ' '.join(sorted(names | collations['root']))

    systems = {r.get('id'):r.get('digits') for r in supplemental('numberingSystems').findall('.//numberingSystem')
               if r.get('type') == 'numeric'}
    tables['digits'] = systems
    lists = {
        'currency_codes': currency_codes(data),
        'numbering_systems': sorted(systems),
        'collation_types': sorted(set.union(*collations.values())),
    }
    with output.open('w') as out:
        print('// Generated by tools/locale_data.py from CLDR 48.2 and ICU 78. Unicode-3.0.\n// clang-format off', file=out)
        print('export module liintl:locale_data;\nimport rstd;\nusing namespace rstd::prelude;'
              '\nusing namespace rstd::literals;\n\nexport namespace liintl::locale_data {', file=out)
        print('struct Table {\n    slice<ref<str>> blocks;\n    slice<unsigned short> offsets;\n    unsigned count;\n    template<rstd::size_t B, rstd::size_t O>\n    constexpr Table(const ref<str> (&text)[B], const unsigned short (&ranges)[O], unsigned n)\n        : blocks(slice<ref<str>>::from_array(text)),\n          offsets(slice<unsigned short>::from_array(ranges)), count(n) {}\n'
              '    auto lookup(ref<str> key) const -> ref<str> {\n'
              '        unsigned first{}, last = count;\n'
              '        while (first < last) {\n'
              '            unsigned mid = (first + last) / 2;\n'
              '            auto line = blocks[usize(mid / 256)].get(usize(offsets[usize(2*mid)]), usize(offsets[usize(2*mid + 1)])).unwrap();\n'
              '            auto [k, v] = line.split_once("="_str).unwrap();\n'
              '            if (k == key) return v;\n'
              '            if (k < key) first = mid + 1;\n'
              '            else last = mid;\n'
              '        }\n        return {};\n    }\n};', file=out)
        for name, table in tables.items():
            write_table(out, name, table)
        for name, keys in lists.items():
            print(f'inline constexpr ref<str> {name}[] = {{', file=out)
            for i in range(0, len(keys), 7):
                print('    '+', '.join(f'"{k}"_str' for k in keys[i:i+7])+',', file=out)
            print('};', file=out)
        print('} // namespace liintl::locale_data', file=out)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('common', type=Path)
    parser.add_argument('icu', type=Path)
    parser.add_argument('--output', type=Path, default=Path(__file__).resolve().parents[1] / 'src/locale_data.cppm')
    args = parser.parse_args()
    generate(args.common, args.icu, args.output)

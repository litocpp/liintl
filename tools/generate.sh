#!/bin/sh
set -eu
if [ "$#" -lt 2 ] || [ "$#" -gt 3 ]; then
    echo "usage: sh tools/generate.sh CLDR_COMMON V8_ROOT [ZONEINFO]" >&2
    exit 2
fi
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
tools="$root/tools"
out="$root/src"
build="$root/../tmp/liintl/generate"
common=$1
icu="$2/third_party/icu/source/data"
vendor="$2/third_party/rust/chromium_crates_io/vendor"
mkdir -p "$build"
export PYTHONDONTWRITEBYTECODE=1
python3 "$tools/calendar_data.py" "$vendor/icu_calendar-v2" "$vendor/calendrical_calculations-v0_2"
python3 "$tools/timezone.py" "$common" "${3:-/usr/share/zoneinfo}"
python3 "$tools/locale_data.py" "$common" "$icu"
python3 "$tools/locale_display.py" "$common" "$icu"
python3 "$tools/locale_plural.py" "$common/supplemental"
python3 "$tools/locale_relative.py" "$icu"
python3 "$tools/number_data.py" "$common" "$icu" > "$build/number_data.cppm"
python3 "$tools/pattern_data.py" "$icu" > "$build/patterns.cppm"
for tool in format_data collation_data; do
    "${CXX:-c++}" -std=c++17 "$tools/$tool.cpp" -licui18n -licuuc -o "$build/$tool"
    "$build/$tool" > "$build/$tool.cppm"
done
for module in number_data patterns format_data collation_data; do
    cp "$build/$module.cppm" "$out/"
done

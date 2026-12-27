#!/usr/bin/env bash
# Builds the mod from source/: compiled/yass/, a folder for PengVIn's mods folder, and release/YASS-PengVIn-<version>.zip with it.
# Needs g++ (C++20), git and Python 3.
set -euo pipefail
cd -- "$(dirname -- "$0")"
mod=compiled/yass
rm -rf "$mod"; mkdir -p "$mod" release
g++ -std=c++20 -O2 -fPIC -shared -s -fvisibility=hidden -fvisibility-inlines-hidden -fno-gnu-unique -Wall -Wextra \
    -Isource/pengvin -Isource/plugin -Wa,-Isource/artwork -Wl,-z,defs,-z,now,-z,relro,--version-script=source/pengvin/exports.map \
    source/plugin/speedo.cpp source/pengvin/art.S -o "$mod/libyass.so" -ldl -pthread
cp source/pengvin/package/* "$mod/"
{ # they have to go with it
    printf 'YASS\n\n'; cat LICENSE
    printf '\nVISE, whose plugin interface YASS uses\n\n'; cat licenses/VISE.txt
    printf '\nPengVIn, whose mod interface YASS uses\n\n'; cat licenses/PENGVIN.txt
    printf '\nDINish, the font of the digits and letters\n\n'; cat licenses/DINISH.txt
} > "$mod/LICENSE"
version=$(sed -n 's/^version = "\(.*\)"/\1/p' "$mod/mod.toml")
grep -q "view(\"$version\")" source/plugin/speedo.cpp || { echo "mod.toml and speedo.cpp have different versions."; exit 1; }
zip="release/YASS-PengVIn-$version.zip"
rm -f "$zip"
(cd compiled && python3 -m zipfile -c "../$zip" yass/)
echo "Built $mod and $zip."

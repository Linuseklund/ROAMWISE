#!/bin/bash
# Lägger Dimma på plats på en Mac och tar bort Apples spärr för osignerade program.
set -e
cd "$(dirname "$0")"

plugins="$HOME/Library/Audio/Plug-Ins"
mkdir -p "$plugins/VST3" "$plugins/Components"

for pair in "Dimma.vst3:VST3" "Dimma.component:Components"; do
    name="${pair%%:*}" folder="$plugins/${pair##*:}"
    if [ ! -d "$name" ]; then
        echo "Hittar inte $name bredvid det här skriptet. Packa upp hela zip-filen och försök igen."
        exit 1
    fi
    rm -rf "${folder:?}/$name"
    cp -R "$name" "$folder/"
    xattr -dr com.apple.quarantine "$folder/$name" 2>/dev/null || true
done

killall -9 AudioComponentRegistrar 2>/dev/null || true
echo "Klart. Starta om musikprogrammet, så ska Dimma finnas där."

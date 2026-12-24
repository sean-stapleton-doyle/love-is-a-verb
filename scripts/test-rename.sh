#!/usr/bin/env bash
# Checks that the plugin still builds after scripts/rename.py: copies the
# working tree to a temporary folder, renames it, builds it and runs its
# tests. The copy doesn't install its plugins (COPY_PLUGINS=OFF).
#
# Love Is A Verb is an effect only (Source/PluginProcessor.h says so with a
# static_assert), so effect is the only kind checked unless you name others.
#
#   scripts/test-rename.sh                 the effect
#   scripts/test-rename.sh instrument      one kind
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

kinds=("$@")
[ ${#kinds[@]} -eq 0 ] && kinds=(effect)

# Share JUCE with the original checkout rather than cloning it again.
export CPM_SOURCE_CACHE="${CPM_SOURCE_CACHE:-$root/.cpm}"

# Use the first ninja on PATH that runs (a broken wrapper can come first).
generator=()
while IFS= read -r candidate; do
    if "$candidate" --version >/dev/null 2>&1; then
        generator=(-G Ninja "-DCMAKE_MAKE_PROGRAM=$candidate")
        break
    fi
done < <(type -ap ninja)

echo "== copying the template to $work"
cd "$root"
git ls-files -z --cached --others --exclude-standard | while IFS= read -r -d '' file; do
    [ -e "$file" ] && printf '%s\0' "$file"
done | tar --null -T - -cf - | tar -xf - -C "$work"

cd "$work"
git init -q
git add -A
git -c user.name=test -c user.email=test@example.invalid commit -q -m template

# The AU type JUCE gives each kind.
au_type() {
    case "$1" in
        effect) echo aufx ;;
        instrument) echo aumu ;;
        midi-effect) echo aumi ;;
    esac
}

for kind in "${kinds[@]}"; do
    echo "== $kind: renaming"
    git checkout -q -- .
    python3 scripts/rename.py "Rename Check" --company "Check Company" \
        --bundle-id com.example.renamecheck --manufacturer Rchk --code Rnc1 --kind "$kind"

    grep -q 'set(PLUGIN_TARGET            "RenameCheck")' CMakeLists.txt
    grep -q "set(PLUGIN_KIND              \"$kind\")" CMakeLists.txt
    grep -q '<title>Rename Check</title>' ui/index.html

    echo "== $kind: building"
    cmake -S . -B "build-$kind" "${generator[@]}" -DCOPY_PLUGINS=OFF -DCMAKE_BUILD_TYPE=Debug
    cmake --build "build-$kind" --parallel

    echo "== $kind: testing"
    ctest --test-dir "build-$kind" --output-on-failure --no-tests=error

    if [ "$(uname)" = Darwin ]; then
        artefacts="build-$kind/RenameCheck_artefacts/Debug"
        grep -q 'com.example.renamecheck' "$artefacts/VST3/Rename Check.vst3/Contents/Info.plist"
        grep -q "<string>$(au_type "$kind")</string>" "$artefacts/AU/Rename Check.component/Contents/Info.plist"
    fi
done

echo "== rename check passed for $(IFS=,; echo "${kinds[*]}" | sed 's/,/, /g')"

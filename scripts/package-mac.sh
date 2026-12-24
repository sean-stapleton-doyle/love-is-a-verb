#!/bin/bash
# Builds the plugin for Intel and Apple silicon, signs it ad hoc and zips it
# with its licences: one zip with the three formats, and one for each format.
# The zips go in build-universal/.
set -euo pipefail
cd "$(dirname "$0")/.."

build=build-universal
version=$(sed -nE 's/^set\(PLUGIN_VERSION +"([^"]+)"\)/\1/p' CMakeLists.txt)
product="Love Is A Verb"
name="LoveIsAVerb-$version-macOS"

# 13.3 is the first macOS whose WebKit has everything the page is built for.
cmake -S . -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    "-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64" \
    -DCMAKE_OSX_DEPLOYMENT_TARGET=13.3 -DCOPY_PLUGINS=OFF "$@"
cmake --build "$build"

out="$build/$name"
rm -rf "$out" "$out"-* "$out"*.zip
mkdir -p "$out"
artefacts="$build/LoveIsAVerb_artefacts/Release"
ditto "$artefacts/VST3/$product.vst3" "$out/$product.vst3"
ditto "$artefacts/AU/$product.component" "$out/$product.component"
ditto "$artefacts/Standalone/$product.app" "$out/$product.app"

for bundle in "$out/$product".*; do
    codesign --force --sign - "$bundle"
    codesign --verify --strict "$bundle"
    archs=$(lipo -archs "$bundle/Contents/MacOS/$product")
    [[ $archs == *arm64* && $archs == *x86_64* ]] || { echo "$bundle is only $archs" >&2; exit 1; }
done

cp LICENSE NOTICES.md "$out/"
cp ui/fonts-OFL.txt "$out/"
sed "s/@VERSION@/$version/g" scripts/install-mac.txt > "$out/Install.txt"
ditto -c -k --keepParent "$out" "$out.zip"

for format in VST3:vst3 AU:component Standalone:app; do
    one="$out-${format%%:*}"
    mkdir "$one"
    ditto "$out/$product.${format##*:}" "$one/$product.${format##*:}"
    cp "$out"/{Install.txt,LICENSE,NOTICES.md,fonts-OFL.txt} "$one/"
    ditto -c -k --keepParent "$one" "$one.zip"
done

ls -1 "$out"*.zip

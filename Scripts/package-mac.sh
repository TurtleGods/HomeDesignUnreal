#!/bin/sh
# Packages the macOS application and writes the release attachment:
#   Saved/Release/Homeform-macOS.zip (+ .sha256)
# The ZIP holds exactly one .app, which is what the in-app updater expects.
#
# NOT YET RUN. Written on Windows from Scripts/package.ps1; it needs a Mac with
# Unreal Engine 5.9 and Xcode. Expect to adjust it on first use, in particular
# the name and location of the .app that BuildCookRun archives, and code signing
# (an unsigned or ad-hoc signed app is blocked by Gatekeeper on other Macs).
#
# Usage: Scripts/package-mac.sh [/path/to/UE_5.9]
set -eu
root="$(cd "$(dirname "$0")/.." && pwd)"
engine="${1:-/Users/Shared/Epic Games/UE_5.9}"
[ -x "$engine/Engine/Build/BatchFiles/RunUAT.sh" ] || { echo "Unreal Engine 5.9 not found at $engine" >&2; exit 1; }
bundled="$root/Content/Homeform/Packs"
rm -rf "$bundled"
cp -R "$root/SourceAssets/model-packs" "$bundled"
trap 'rm -rf "$bundled"' EXIT
"$engine/Engine/Build/BatchFiles/RunUAT.sh" BuildCookRun -project="$root/HomeformB09.uproject" -noP4 -platform=Mac \
    -clientconfig=Development -build -cook -stage -pak -archive -archivedirectory="$root/Saved/Packaged" -utf8output -unattended
app="$(find "$root/Saved/Packaged/Mac" -maxdepth 1 -name '*.app' | head -n 1)"
[ -n "$app" ] || { echo "No .app in Saved/Packaged/Mac" >&2; exit 1; }
mkdir -p "$root/Saved/Release"
zip="$root/Saved/Release/Homeform-macOS.zip"
rm -f "$zip"
# ditto keeps the bundle's permissions, links and signature intact.
/usr/bin/ditto -c -k --keepParent "$app" "$zip"
printf '%s  Homeform-macOS.zip\n' "$(shasum -a 256 "$zip" | cut -d ' ' -f 1)" > "$zip.sha256"
echo "Release attachment: $zip"

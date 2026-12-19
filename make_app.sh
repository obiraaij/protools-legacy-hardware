#!/bin/sh
# Build "/Applications/Pro Tools Legacy Hardware.app": a double-clickable starter that launches
# the untouched, native Pro Tools with the shim. Pass another path as the first argument to put it
# somewhere else.
#
# The shim lives inside this starter and not inside Pro Tools.app. Adding anything to
# Pro Tools.app breaks Avid's code signature (and with it PACE and the macOS privacy
# permissions), and every Pro Tools update would wipe it anyway.
set -e
cd "$(dirname "$0")"
APP="${1:-/Applications/Pro Tools Legacy Hardware.app}"
PT="/Applications/Pro Tools.app"
# $APP gets rm -rf'd below, so refuse anything that is not an .app bundle
case "$APP" in *.app) ;; *) echo "target must end in .app: $APP" >&2; exit 1 ;; esac
[ -d "$PT" ] || { echo "not found: $PT" >&2; exit 1; }

clang -arch arm64 -dynamiclib -Wall -o rosetta_shim.dylib rosetta_shim.c
rm -rf "$APP"
# The whole app is one line of AppleScript. See start.sh for why Pro Tools is started this way.
osacompile -o "$APP" -e 'do shell script "env -i /usr/bin/open --arch arm64 -a \"Pro Tools\" --env DYLD_INSERT_LIBRARIES=" & quoted form of POSIX path of (path to resource "rosetta_shim.dylib")'
cp rosetta_shim.dylib "$APP/Contents/Resources/"
# Give it Pro Tools' own icon so I recognise it in the Dock. osacompile ships its applet icon
# in Assets.car, which wins over applet.icns unless it is removed.
cp "$PT/Contents/Resources/ProTools.icns" "$APP/Contents/Resources/applet.icns"
rm -f "$APP/Contents/Resources/Assets.car"
plutil -remove CFBundleIconName "$APP/Contents/Info.plist" 2>/dev/null || true
plutil -replace CFBundleIdentifier -string local.protools-legacy-hardware "$APP/Contents/Info.plist"
# Ad-hoc signature: the files inside the bundle changed after osacompile signed it
codesign --force -s - "$APP"
touch "$APP"
echo "built: $APP"

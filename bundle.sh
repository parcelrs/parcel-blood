#!/bin/sh
# Builds "Parcel Blood.app" next to the sources. macOS shows notifications only for an app like this, not for a bare
# program. Usage: ./bundle.sh
set -eu
cd "$(dirname "$0")"
# The version the packages are pinned to, whichever one is the default.
BLOOD="$HOME/.blood/toolchains/v0.0.28/blood"
[ -x "$BLOOD" ] || { echo "Blood 0.0.28 is needed: blood toolchain install v0.0.28"; exit 1; }
VERSION="$(sed -n 's/^pub const VERSION: str = "\(.*\)"$/\1/p' src/window/start_view.blood)"
[ -n "$VERSION" ] || { echo "No version in src/window/start_view.blood"; exit 1; }
"$BLOOD" build parcel.main -o parcel
APP="Parcel Blood.app"
NEW=".Parcel Blood.new.app"
rm -rf "./$NEW"; mkdir -p "$NEW/Contents/MacOS" "$NEW/Contents/Resources"
cp parcel "$NEW/Contents/MacOS/Parcel Blood"
ICON="ParcelBlood.icns"
[ -f "$ICON" ] && cp "$ICON" "$NEW/Contents/Resources/Parcel.icns"
# File icons and logos (MIT, see symbols/LICENSE).
cp -R symbols "$NEW/Contents/Resources/symbols"
# The licences of what is inside go with the app: ours, the icons', and Blood's with what it is made of.
LIC="$NEW/Contents/Resources/licenses"; mkdir -p "$LIC"
cp LICENSE LICENSE-LUCIDE LICENSE-LOBEHUB "$LIC/"
FROM="$(dirname "$BLOOD")"
cp "$FROM/LICENSE" "$LIC/LICENSE-BLOOD"; cp "$FROM/THIRD-PARTY-NOTICES.md" "$LIC/BLOOD-THIRD-PARTY-NOTICES.md"; cp "$FROM/UNICODE-LICENSE.txt" "$LIC/"
cat > "$NEW/Contents/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
  <key>CFBundleName</key><string>Parcel Blood</string>
  <key>CFBundleDisplayName</key><string>Parcel Blood</string>
  <key>CFBundleIdentifier</key><string>com.insya.parcel.blood</string>
  <key>CFBundleExecutable</key><string>Parcel Blood</string>
  <key>CFBundleIconFile</key><string>Parcel</string>
  <key>CFBundlePackageType</key><string>APPL</string>
  <key>CFBundleShortVersionString</key><string>$VERSION</string>
  <key>CFBundleVersion</key><string>$VERSION</string>
  <key>LSMinimumSystemVersion</key><string>15.0</string>
  <key>NSHighResolutionCapable</key><true/>
  <!-- A relay on the own network may have no certificate; what goes through it is encrypted by itself. -->
  <key>NSAppTransportSecurity</key><dict><key>NSAllowsArbitraryLoads</key><true/></dict>
</dict></plist>
PLIST
# macOS keeps the permission to notify for a stable signature, not for one that changes with every build.
IDENTITY="${PARCEL_SIGN_IDENTITY:-$(security find-identity -v -p codesigning 2>/dev/null | sed -n 's/.*"\(Apple Development:[^"]*\)".*/\1/p' | head -1)}"
if [ -n "$IDENTITY" ] && codesign --force --sign "$IDENTITY" "$NEW" >/dev/null 2>&1; then echo "Signed"; else codesign --force --sign - "$NEW"; echo "Signed ad hoc"; fi
rm -rf "./$APP"; mv "$NEW" "$APP"
echo "Built $APP"

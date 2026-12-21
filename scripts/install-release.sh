#!/usr/bin/env bash
# Build OpenKey (macOS, Release, ad-hoc signed) and install it to /Applications.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
PROJECT="$ROOT/Sources/OpenKey/macOS/OpenKey.xcodeproj"
BUNDLE_ID="com.tuyenmai.openkey"
DEST="/Applications/OpenKey.app"
BUILD_DIR="$(mktemp -d "${TMPDIR:-/tmp}/openkey-build.XXXXXX")"
trap 'rm -rf "$BUILD_DIR"' EXIT

# 10.13: Xcode 26 no longer ships libarclite for the project's 10.10 target.
xcodebuild -project "$PROJECT" -scheme OpenKey -configuration Release \
  -derivedDataPath "$BUILD_DIR" \
  MACOSX_DEPLOYMENT_TARGET=10.13 \
  CODE_SIGN_IDENTITY=- CODE_SIGN_STYLE=Manual DEVELOPMENT_TEAM= \
  -quiet build

APP="$BUILD_DIR/Build/Products/Release/OpenKey.app"
[ -d "$APP" ] || { echo "build output not found: $APP" >&2; exit 1; }

osascript -e "tell application id \"$BUNDLE_ID\" to quit" 2>/dev/null || true
for _ in 1 2 3 4 5; do pgrep -x OpenKey >/dev/null || break; sleep 1; done
pkill -x OpenKey 2>/dev/null || true

rm -rf "$DEST"
ditto "$APP" "$DEST"

# The new ad-hoc signature invalidates the old Accessibility grant; drop the stale entry so the prompt reappears.
tccutil reset Accessibility "$BUNDLE_ID" >/dev/null || true

open "$DEST"
open "x-apple.systempreferences:com.apple.preference.security?Privacy_Accessibility"
echo "Installed $DEST — grant Accessibility to OpenKey, then restart it."

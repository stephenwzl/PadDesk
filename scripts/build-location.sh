#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later

# Builds the location daemon (guest/location, arm64e, iOS and macOS) into
# build/guest-location/, ad hoc signed with its entitlements. The app puts it
# into the root's /usr/libexec at every boot (GuestFiles) and fwprep registers its job.
# It is built and signed beside its place and put there only once both are done: a binary
# without its entitlements could read no fix.
set -eu
cd "$(dirname "$0")/.."
O=build/guest-location
mkdir -p "$O"
T="$O/idroid-location.new"
rm -f "$T"
trap 'rm -f "$T" "$T.entitlements"' EXIT
xcrun -sdk iphoneos clang -arch arm64e -miphoneos-version-min=27.0 -O1 -Wall -fobjc-arc \
  -framework Foundation -framework CoreLocation -framework ExternalAccessory guest/location/idroid-location.m -o "$T"
codesign -f -s - --entitlements guest/location/entitlements.plist "$T"
mv "$T" "$O/idroid-location"
ls -l "$O/idroid-location"

xcrun -sdk macosx clang -arch arm64e -mmacosx-version-min=27.0 -O1 -Wall -fobjc-arc -fblocks \
  -framework Foundation -framework CoreLocation guest/location/idroid-location.m -o "$T"
# Only iOS monitors external GPS accessories.
plutil -remove 'com\.apple\.private\.externalaccessory\.showallaccessories' -o "$T.entitlements" guest/location/entitlements.plist
codesign -f -s - --entitlements "$T.entitlements" "$T"
mv "$T" "$O/idroid-location-mac"
ls -l "$O/idroid-location-mac"

#!/bin/bash

#
# Copyright (C) 2026 Neil Rackett
# SPDX-License-Identifier: GPL-3.0-or-later
#

# Stop at the first failure. Without this a failed RP build carried on,
# and the copy below found the previous build's UF2 still in rp/dist and
# published it under the new version number.
set -e

# Get the absolute path of the current script
SCRIPT_DIR=$(dirname "$(realpath "$0")") 

# Ensure all required arguments are provided
if [ -z "$1" ] || [ -z "$2" ] || [ -z "$3" ]; then
    echo "Usage: $0 <board_type> <build_type> <app_uuid_key>"
    echo "Example: $0 pico|pico_w debug|release 123e4567-e89b-12d3-a456-426614174000"
    exit 1
fi

# Which game: MD/DOOM, or with HEXEN=1 MD/Hexen, with HERETIC=1 MD/Heretic or
# with STRIFE=1 MD/Strife
if [ "${HEXEN:-0}" = "1" ]; then
    GAME=hexen
elif [ "${HERETIC:-0}" = "1" ]; then
    GAME=heretic
elif [ "${STRIFE:-0}" = "1" ]; then
    GAME=strife
else
    GAME=doom
fi

# Increment the game's patch version (version-doom.txt, version-hexen.txt,
# version-heretic.txt or version-strife.txt) on every build run and sync
# sub-project files
GAME=$GAME "$SCRIPT_DIR/tools/bump_version.sh" --repo-root "$SCRIPT_DIR"

# Display the version information
VERSION=$(cat version-$GAME.txt)
export VERSION
echo "Version: $VERSION"

# Set the board type to be used for building
export BOARD_TYPE=$1
echo "Board type: $BOARD_TYPE"

# Set the release or debug build type (normalized to lowercase so callers
# may pass "Release"/"Debug" -- matches rp/build.sh's own normalization).
export BUILD_TYPE=$(echo "$2" | tr '[:upper:]' '[:lower:]')
echo "Build type: $BUILD_TYPE"

# Set the APP_UUID_KEY of the app to be built
export APP_UUID_KEY=$3
echo "App UUID Key: $APP_UUID_KEY"

# Set the game's dist directory. Delete previous contents if any
DIST=dist/$GAME
echo "Delete previous $DIST directory"
rm -rf "$DIST"
mkdir -p "$DIST"

# Build the project in the target architecture
echo "Building target project"
cd target/atarist
./build.sh "$SCRIPT_DIR/target/atarist" release
cd ../..
echo "Done building target project"

# Build the rp project in the RP architecture
echo "Building rp project"
cd rp
./build.sh "$BOARD_TYPE" "$BUILD_TYPE"
if [ "$BUILD_TYPE" = "release" ]; then
    cp  ./dist/rp-$BOARD_TYPE.uf2 "../$DIST/rp.uf2"
else
    cp  ./dist/rp-$BOARD_TYPE-$BUILD_TYPE.uf2 "../$DIST/rp.uf2"
fi
cd ..
echo "Done building rp project"

# Fail loudly if the RP firmware wasn't produced, instead of continuing
# and leaving an empty $DIST for downstream steps (e.g. the CI release job,
# which then fails on a confusing `cp` of the UF2).
if [ ! -f "$DIST/rp.uf2" ]; then
    echo "ERROR: RP firmware not produced ($DIST/rp.uf2 missing). Aborting."
    exit 1
fi

# Calculate the md5sum of the generated rp.uf2 file
md5sum "$DIST/rp.uf2" > "$DIST/rp.uf2.md5sum"

# Show the md5sum of the generated rp.uf2 file
echo "md5sum of the generated rp.uf2 file:"
cat "$DIST/rp.uf2.md5sum"

# Now inform the user that the build is complet and must
# modify the app.json file with the new md5sum and the UUID
echo "Build completed successfully. Please update the app.json file with the new md5sum and the UUID"

# Rename the file to the standard name <APP_UUID>.uf2
mv "$DIST/rp.uf2" "$DIST/$APP_UUID_KEY.uf2"

# The game's descriptor
APP_JSON=desc/app-$GAME.json
if [ ! -f "$APP_JSON" ]; then
    echo "$APP_JSON not found. Please create one."
    exit 1
fi

# Copy it to the dist directory
cp "$APP_JSON" "$DIST/app.json"

# Use portable sed for Linux and macOS
if [ "$(uname)" = "Darwin" ]; then
    sed -i '' "s/<APP_UUID>/$APP_UUID_KEY/g" "$DIST/app.json"
    sed -i '' "s/<BINARY_MD5_HASH>/$(cat "$DIST/rp.uf2.md5sum" | cut -d ' ' -f 1)/g" "$DIST/app.json"
    sed -i '' "s/<APP_VERSION>/$VERSION/g" "$DIST/app.json"
else
    sed -i "s/<APP_UUID>/$APP_UUID_KEY/g" "$DIST/app.json"
    sed -i "s/<BINARY_MD5_HASH>/$(cat "$DIST/rp.uf2.md5sum" | cut -d ' ' -f 1)/g" "$DIST/app.json"
    sed -i "s/<APP_VERSION>/$VERSION/g" "$DIST/app.json"
fi

mv "$DIST/$APP_UUID_KEY.uf2" "$DIST/$APP_UUID_KEY-$VERSION.uf2"

# Show the content of the $APP_UUID_KEY.json file
echo "Content of the $APP_UUID_KEY.json file:"
mv "$DIST/app.json" "$DIST/$APP_UUID_KEY.json"
cat "$DIST/$APP_UUID_KEY.json"

# Done
exit 0

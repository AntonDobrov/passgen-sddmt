#!/usr/bin/env bash
# Copyright 2026 Anton Dobrov
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

set -euo pipefail

export LC_ALL=C
umask 022

# Project information

PROJECT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"

cd "$PROJECT_DIR"

NAME=passgen
VERSION="$(cat VERSION)"
ARCH="$(dpkg --print-architecture)"

# Validate release tag against the project version.

if [[ ${GITHUB_REF_TYPE:-} == tag ]]; then
    EXPECTED_TAG="v${VERSION}"
    ACTUAL_TAG="${GITHUB_REF_NAME:-}"

    if [[ "$ACTUAL_TAG" != "$EXPECTED_TAG" ]]; then
        printf 'Error: Git tag %s does not match VERSION (expected %s)\n' \
            "$ACTUAL_TAG" "$EXPECTED_TAG" >&2
        exit 1
    fi
fi

PACKAGE="${NAME}_${VERSION}_${ARCH}"

# Temporary build environment

mkdir -p build dist

WORK_DIR="$(mktemp -d "$PROJECT_DIR/build/deb.XXXXXX")"

trap 'rm -rf -- "$WORK_DIR"' EXIT

BUILD_DIR="$WORK_DIR/release"
PACKAGE_ROOT="$WORK_DIR/$PACKAGE"

# Debian hardening flags

export DEB_BUILD_MAINT_OPTIONS="hardening=+all"

export CPPFLAGS="$(dpkg-buildflags --get CPPFLAGS)"
export CXXFLAGS="$(dpkg-buildflags --get CXXFLAGS) $CPPFLAGS"
export LDFLAGS="$(dpkg-buildflags --get LDFLAGS)"

# Build release

cmake -S . -B "$BUILD_DIR" \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX=/usr \
    -DBUILD_TESTING=OFF

cmake --build "$BUILD_DIR" --parallel

# Install files into the staging directory

DESTDIR="$PACKAGE_ROOT" \
    cmake --install "$BUILD_DIR" --strip

# Resolve runtime dependencies

mkdir -p "$WORK_DIR/debian"
touch "$WORK_DIR/debian/control"

DEPENDENCY_OUTPUT="$(
    cd "$WORK_DIR"

    dpkg-shlibdeps -O -e"$PACKAGE_ROOT/usr/bin/$NAME"
)"

DEPENDS="$(
    printf '%s\n' "$DEPENDENCY_OUTPUT" |
        sed -n 's/^shlibs:Depends=//p'
)"

if [[ -z "$DEPENDS" ]]; then
    echo "Error: Failed to determine runtime dependencies" >&2
    exit 1
fi

# Generate package metadata

SIZE="$(du -sk "$PACKAGE_ROOT" | cut -f1)"

mkdir -p "$PACKAGE_ROOT/DEBIAN"

sed \
    -e "s/@VERSION@/$VERSION/g" \
    -e "s/@ARCH@/$ARCH/g" \
    -e "s/@DEPENDS@/$DEPENDS/g" \
    -e "s/@SIZE@/$SIZE/g" \
    packaging/DEBIAN/control \
    > "$PACKAGE_ROOT/DEBIAN/control"

install -m 0644 \
    packaging/DEBIAN/conffiles \
    "$PACKAGE_ROOT/DEBIAN/conffiles"

# Build Debian package

dpkg-deb --root-owner-group --build \
    "$PACKAGE_ROOT" \
    "$WORK_DIR/$PACKAGE.deb"

mv -f "$WORK_DIR/$PACKAGE.deb" "dist/$PACKAGE.deb"

echo "Package created: dist/$PACKAGE.deb"

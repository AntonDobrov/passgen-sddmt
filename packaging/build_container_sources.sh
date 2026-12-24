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

IMAGE="${1:?Application image is required}"
SOURCE_IMAGE="${2:?Source image name is required}"

WORK_DIR=$(mktemp -d)
trap 'rm -rf -- "$WORK_DIR"' EXIT

mkdir -p "$WORK_DIR/ubuntu"

git archive \
    --format=tar.gz \
    --prefix=passgen/ \
    HEAD > "$WORK_DIR/passgen.tar.gz"

docker run --rm \
    --entrypoint dpkg-query \
    "$IMAGE" \
    -W \
    -f='${db:Status-Abbrev}\t${binary:Package}\t${Version}\t${source:Package}\t${source:Version}\n' \
    > "$WORK_DIR/packages.tsv"

# Select unique source packages, excluding Passgen itself
awk -F '\t' '
    $1 ~ /^ii/ && $4 != "passgen" {
        if ($4 == "" || $5 == "") {
            exit 1
        }
        print $4 "=" $5
    }
' "$WORK_DIR/packages.tsv" |
    sort -u > "$WORK_DIR/ubuntu-sources.txt"

test -s "$WORK_DIR/ubuntu-sources.txt"

# Download exact Ubuntu source package versions
docker run --rm \
    --user 0:0 \
    --mount "type=bind,source=$WORK_DIR,target=/sources" \
    --entrypoint /bin/bash \
    "$IMAGE" \
    -euo pipefail -c '
        sed -i "s/^Types: deb$/Types: deb deb-src/" \
            /etc/apt/sources.list.d/ubuntu.sources

        apt-get update -o APT::Update::Error-Mode=any

        cd /sources/ubuntu

        while IFS= read -r package; do
            echo "Downloading source package: $package"

            if ! apt-get source --download-only --only-source "$package"; then
                echo "APT download failed. Trying Launchpad: $package"

                if ! command -v pull-lp-source >/dev/null 2>&1; then
                    apt-get install -y --no-install-recommends ubuntu-dev-tools
                fi

                name="${package%%=*}"
                version="${package#*=}"

                pull-lp-source --download-only "$name" "$version"
            fi
        done < /sources/ubuntu-sources.txt
    '

# Build a separate image containing source materials only.
docker build \
    -t "$SOURCE_IMAGE" \
    -f - "$WORK_DIR" <<'DOCKERFILE'
FROM scratch
COPY . /sources/
DOCKERFILE

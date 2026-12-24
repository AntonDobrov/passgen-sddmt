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

IMAGE="${1:?Docker image is required}"
VERSION="$(cat VERSION)"
TOKEN="local-test-token"

CONTAINER=$(docker run -d \
    -p 127.0.0.1::8080 \
    -e APP_API_TOKEN="$TOKEN" \
    "$IMAGE")

cleanup() {
    docker logs "$CONTAINER" >&2 || true
    docker rm -f "$CONTAINER" >/dev/null 2>&1 || true
}

trap cleanup EXIT

# Wait for the container to become healthy.
for ((i = 0; i < 30; i++)); do
    HEALTH=$(docker inspect \
        --format '{{.State.Health.Status}}' "$CONTAINER")

    if [[ "$HEALTH" == "healthy" ]]; then
        break
    fi

    sleep 2
done

if [[ "$HEALTH" != "healthy" ]]; then
    echo "FAIL: Container is not healthy" >&2
    exit 1
fi

ADDRESS=$(docker port "$CONTAINER" 8080/tcp)
BASE_URL="http://$ADDRESS"

# Verify the runtime user
test "$(docker exec "$CONTAINER" id -u)" = "10001"

# Verify service endpoints.
curl -fsS --max-time 5 "$BASE_URL/health" |
    python3 -c 'import json, sys; assert json.load(sys.stdin)["status"] == "ok"'

curl -fsS --max-time 5 "$BASE_URL/ready" |
    python3 -c 'import json, sys; assert json.load(sys.stdin)["status"] == "ready"'

curl -fsS --max-time 5 "$BASE_URL/version" |
    python3 -c '
import json, sys
assert json.load(sys.stdin)["version"] == sys.argv[1]
' "$VERSION"

# Verify password generation
curl -fsS --max-time 5 "$BASE_URL/api/v1/generate" \
    -H "Authorization: Bearer $TOKEN" \
    -H "Content-Type: application/json" \
    -d '{"length":32,"classes":"ld"}' |
    python3 -c '
import json, sys, string

password = json.load(sys.stdin)["password"]

assert len(password) == 32
assert all(c in string.ascii_lowercase + string.digits for c in password)
'

# Verify authentication
STATUS=$(curl -sS --max-time 5 \
    -o /dev/null \
    -w '%{http_code}' \
    "$BASE_URL/api/v1/generate" \
    -H "Content-Type: application/json" \
    -d '{"length":32,"classes":"ld"}')

test "$STATUS" = "401"

# Verify licensing information
docker exec "$CONTAINER" sh -ec '
    for pkg in passgen libsodium23 libzxcvbn0 libmicrohttpd12t64
    do
        test -r "/usr/share/doc/$pkg/copyright"
    done

    test -r /usr/share/common-licenses/Apache-2.0
    test -r /usr/share/common-licenses/LGPL-2.1
'

# Verify graceful shutdown
docker stop --time 5 "$CONTAINER" >/dev/null

test "$(docker inspect \
    --format '{{.State.ExitCode}}' "$CONTAINER")" = "0"

echo "PASS: Docker tests"

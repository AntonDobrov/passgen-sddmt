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

FROM ubuntu:24.04

ARG DEB_FILE

COPY ${DEB_FILE} /tmp/passgen.deb

RUN apt-get update \
    && apt-get install -y --no-install-recommends \
        /tmp/passgen.deb \
        curl \
    && apt-get clean \
    && rm -rf /var/lib/apt/lists/* /tmp/passgen.deb

ENV APP_PORT=8080

EXPOSE 8080

USER 10001:10001

STOPSIGNAL SIGTERM

HEALTHCHECK --interval=10s --timeout=3s --start-period=5s --retries=3 \
    CMD curl -fsS --max-time 2 -o /dev/null \
        "http://127.0.0.1:${APP_PORT}/health" || exit 1

CMD ["/usr/bin/passgen", "serve"]

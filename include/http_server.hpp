// Copyright 2026 Anton Dobrov
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.
#pragma once

namespace passgen::http {

/**
 * Starts the HTTP API server using APP_PORT and APP_API_TOKEN.
 *
 * Blocks until SIGINT or SIGTERM, then stops the server and releases
 * its resources. Does not read the CLI generation configuration.
 *
 * @throws std::invalid_argument If the server configuration is invalid.
 * @throws std::runtime_error If server initialization or shutdown fails.
 */
void serve();

} // namespace passgen::http

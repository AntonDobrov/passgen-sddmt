# Copyright 2026 Anton Dobrov
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#     http://www.apache.org/licenses/LICENSE-2.0
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

import http.client
import json
import math
import os
import signal
import socket
import string
import subprocess
import sys
import tempfile
import time
import unittest
from http import HTTPStatus

TOKEN = "passgen-test-token.Abc_123"
AUTH = {"Authorization": f"Bearer {TOKEN}", "Content-Type": "application/json"}
GENERATE = "/api/v1/generate"
ASSESS = "/api/v1/assess"
SECRET_FIXTURE = "Only-a-synthetic-test-password_713"
ALPHABETS = {
    "l": string.ascii_lowercase,
    "u": string.ascii_uppercase,
    "d": string.digits,
    "s": "!@#$%^&*()-_=+",
}
SANITIZER_MARKERS = (
    "AddressSanitizer", "LeakSanitizer", "UndefinedBehaviorSanitizer", "runtime error:",
)
VALID = b'{"length":16,"classes":"ld"}'


def free_port():
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as listener:
        listener.bind(("127.0.0.1", 0))
        return listener.getsockname()[1]


def server_env():
    return dict(os.environ, APP_PORT=str(free_port()), APP_API_TOKEN=TOKEN)


class Server:
    """Start an independent server and verify its shutdown"""

    def __init__(self):
        self.env = server_env()
        self.port = int(self.env["APP_PORT"])
        self.log = None
        self.process = None

    def start(self):
        self.log = tempfile.TemporaryFile()
        self.process = subprocess.Popen(
            [BINARY, "serve"], env=self.env,
            stdin=subprocess.DEVNULL, stdout=self.log, stderr=self.log,
        )
        deadline = time.monotonic() + 8
        while time.monotonic() < deadline:
            if self.process.poll() is not None:
                raise AssertionError(f"Server exited during startup: {self.process.returncode}")
            try:
                with socket.create_connection(("127.0.0.1", self.port), timeout=0.2):
                    return
            except OSError:
                time.sleep(0.05)
        raise AssertionError("Server did not start listening")

    def stop(self, sig=signal.SIGTERM):
        if self.process is None:
            if self.log is not None:
                self.log.close()
            return
        if self.process.poll() is None:
            self.process.send_signal(sig)
        try:
            self.process.wait(timeout=5)
        except subprocess.TimeoutExpired:
            self.process.kill()
            self.process.wait()
            raise AssertionError("Server did not shut down gracefully")
        finally:
            self.log.seek(0)
            output = self.log.read().decode("utf-8", errors="replace")
            self.log.close()
            self.log = None
            if any(marker in output for marker in SANITIZER_MARKERS):
                raise AssertionError("Sanitizer reported an error:\n" + output)
            if TOKEN in output or SECRET_FIXTURE in output:
                raise AssertionError("Sensitive test data appeared in server logs")
        if self.process.returncode != 0:
            raise AssertionError(f"Server exited with code {self.process.returncode}:\n{output}")

    def request(self, method, path, body=None, headers=None):
        connection = http.client.HTTPConnection("127.0.0.1", self.port, timeout=3)
        try:
            if isinstance(headers, list):
                connection.putrequest(method, path)
                for name, value in headers:
                    connection.putheader(name, value)
                connection.putheader("Content-Length", str(len(body or b"")))
                connection.endheaders(body)
            else:
                connection.request(method, path, body=body, headers=headers or {})
            response = connection.getresponse()
            return response.status, response.headers, response.read()
        finally:
            connection.close()

    def head(self, path):
        with socket.create_connection(("127.0.0.1", self.port), timeout=3) as connection:
            connection.sendall(
                f"HEAD {path} HTTP/1.1\r\nHost: localhost:{self.port}\r\n"
                "Connection: close\r\n\r\n".encode("ascii")
            )
            with connection.makefile("rb") as stream:
                status_line = stream.readline()
                status = int(status_line.split(b" ", 2)[1])
                headers = http.client.parse_headers(stream)
                body = stream.read()
        return status, headers, body


class HttpTests(unittest.TestCase):
    def setUp(self):
        self.server = Server()
        self.addCleanup(self.server.stop)
        self.server.start()

    def post(self, path=GENERATE, body=VALID, headers=AUTH):
        return self.server.request("POST", path, body, headers)

    def json_post(self, path, payload):
        return self.post(path, json.dumps(payload).encode("utf-8"))

    def check_headers(self, response, media_type):
        _, headers, _ = response
        self.assertEqual(headers.get("Cache-Control"), "no-store")
        self.assertEqual(headers.get("Content-Type", "").split(";")[0].strip().lower(),
                         media_type)

    def success(self, response):
        self.assertEqual(response[0], 200, response[2])
        self.check_headers(response, "application/json")
        return json.loads(response[2].decode("utf-8"))

    def problem(self, response, status, code):
        self.assertEqual(response[0], status, response[2])
        self.check_headers(response, "application/problem+json")
        payload = json.loads(response[2].decode("utf-8"))
        self.assertEqual(payload["type"], "about:blank")
        if status != 413:
            self.assertEqual(payload["title"], HTTPStatus(status).phrase)
        else:
            self.assertIn(payload["title"], ("Content Too Large", "Payload Too Large",
                                            "Request Entity Too Large"))
        self.assertEqual(payload["status"], status)
        self.assertEqual(payload["code"], code)
        self.assertIsInstance(payload["detail"], str)
        self.assertTrue(payload["detail"])
        self.assertNotIn(TOKEN, response[2].decode("utf-8"))
        self.assertNotIn(SECRET_FIXTURE, response[2].decode("utf-8"))
        return payload

    def password(self, response, length, classes):
        payload = self.success(response)
        self.assertEqual(set(payload), {"password"})
        password = payload["password"]
        self.assertIsInstance(password, str)
        self.assertEqual(len(password), length)
        allowed = set("".join(ALPHABETS[c] for c in classes))
        self.assertTrue(set(password) <= allowed, "Password contains forbidden characters")

    def test_routes(self):
        for path, expected in (
            ("/health", {"status": "ok"}),
            ("/ready", {"status": "ready"}),
            ("/version", {"version": VERSION, "hostname": socket.gethostname()}),
        ):
            with self.subTest(path=path):
                self.assertEqual(self.success(self.server.request("GET", path)), expected)
                head = self.server.head(path)
                self.assertEqual(head[0], 200)
                self.assertEqual(head[1].get("Cache-Control"), "no-store")
                self.assertEqual(head[2], b"")

        for path in ("/unknown", "/Health", "/health/", "/api/v2/generate",
                     "/api/generate", GENERATE + "/"):
            with self.subTest(path=path):
                self.problem(self.server.request("GET", path), 404, "NOT_FOUND")

        for method, path, allowed in (
            ("POST", "/health", {"GET", "HEAD"}),
            ("GET", GENERATE, {"POST"}),
            ("PUT", ASSESS, {"POST"}),
        ):
            with self.subTest(method=method, path=path):
                response = self.server.request(method, path)
                self.problem(response, 405, "METHOD_NOT_ALLOWED")
                self.assertEqual(set(response[1].get("Allow", "").replace(" ", "").split(",")),
                                 allowed)

        for path in ("/health?x=1", "/ready?x=1"):
            self.problem(self.server.request("GET", path), 400, "INVALID_REQUEST")
        self.problem(self.post(GENERATE + "?x=1"), 400, "INVALID_REQUEST")
        self.problem(self.server.request("GET", "/version", b"x"), 400, "INVALID_REQUEST")
        head = self.server.head("/unknown")
        self.assertEqual(head[0], 404)
        self.assertEqual(head[1].get("Cache-Control"), "no-store")
        self.assertEqual(head[2], b"")

    def test_auth(self):
        for path, body in ((GENERATE, VALID), (ASSESS, b'{"password":"example123"}')):
            for credentials in (None, "", "Basic abc", "Bearer", "Bearer incorrect",
                                f"Bearer {TOKEN.upper()}"):
                with self.subTest(path=path, credentials=credentials):
                    headers = {"Content-Type": "application/json"}
                    if credentials is not None:
                        headers["Authorization"] = credentials
                    response = self.post(path, body, headers)
                    self.problem(response, 401, "INVALID_TOKEN")
                    self.assertEqual(response[1].get("WWW-Authenticate"),
                                     'Bearer realm="passgen"')

        response = self.post(headers=[
            ("Content-Type", "application/json"),
            ("Authorization", f"Bearer {TOKEN}"),
            ("Authorization", f"Bearer {TOKEN}"),
        ])
        self.problem(response, 401, "INVALID_TOKEN")
        self.assertEqual(response[1].get("WWW-Authenticate"), 'Bearer realm="passgen"')
        self.password(self.post(headers=dict(AUTH, Authorization=f"bEaReR {TOKEN}")),
                      16, "ld")
        self.problem(self.post(body=b"not json", headers={}), 401, "INVALID_TOKEN")

    def test_http_format(self):
        for media_type in (None, "text/plain", "application/json; charset=latin1",
                           "application/json; unknown=yes"):
            with self.subTest(media_type=media_type):
                headers = {"Authorization": AUTH["Authorization"]}
                if media_type is not None:
                    headers["Content-Type"] = media_type
                self.problem(self.post(headers=headers), 415, "UNSUPPORTED_MEDIA_TYPE")

        for media_type in ("application/json; charset=utf-8", "Application/JSON"):
            self.password(self.post(headers={**AUTH, "Content-Type": media_type}), 16, "ld")
        self.password(self.post(headers={**AUTH, "Accept": "text/plain"}), 16, "ld")
        self.password(self.post(headers={**AUTH, "Content-Encoding": "identity"}), 16, "ld")
        self.problem(self.post(headers={**AUTH, "Content-Encoding": "gzip"}),
                     415, "UNSUPPORTED_MEDIA_TYPE")

        for body in (b"", b"{", b'{"length":16,"classes":"\xff"}', VALID + b"{}"):
            with self.subTest(body=body):
                self.problem(self.post(body=body), 400, "INVALID_JSON")

        for body in (b"[]", b"null", b"42", b"{}", b'{"length":16}',
                     b'{"classes":"ld"}',
                     b'{"length":16,"classes":"ld","extra":true}',
                     b'{"length":16,"length":16,"classes":"ld"}'):
            with self.subTest(body=body):
                self.problem(self.post(body=body), 400, "INVALID_REQUEST")

        limit = VALID.ljust(4096, b" ")
        self.password(self.post(body=limit), 16, "ld")
        self.problem(self.post(body=limit + b" "), 413, "BODY_TOO_LARGE")
        self.password(self.post(body=iter([limit[:2048], limit[2048:]])), 16, "ld")
        self.problem(self.post(body=iter([limit, b" "])), 413, "BODY_TOO_LARGE")

    def test_generate(self):
        for length, classes in ((1, "luds"), (1024, "luds"), (32, "l"),
                                (32, "u"), (32, "d"), (32, "s"),
                                (32, "ld"), (32, "sdul")):
            with self.subTest(length=length, classes=classes):
                self.password(self.json_post(GENERATE, {"length": length, "classes": classes}),
                              length, classes)

        for length in (0, 1025, -1, True, "16", 16.0, None):
            with self.subTest(length=length):
                self.problem(self.json_post(GENERATE, {"length": length, "classes": "ld"}),
                             400, "INVALID_LENGTH")
        self.problem(self.post(body=b'{"length":1e1,"classes":"ld"}'), 400, "INVALID_LENGTH")

        for classes in ("", "ll", "ludsl", "L", "lower", "l,d", "l d", "x", None, ["l"]):
            with self.subTest(classes=classes):
                self.problem(self.json_post(GENERATE, {"length": 16, "classes": classes}),
                             400, "INVALID_CLASSES")
        self.problem(self.json_post(GENERATE, {"length": 0, "classes": ""}),
                     400, "INVALID_LENGTH")

    def test_assess(self):
        categories = ("Very weak", "Weak", "Moderate", "Strong", "Very strong")

        def assess(password):
            payload = self.success(self.json_post(ASSESS, {"password": password}))
            self.assertEqual(set(payload), {"estimated_bits", "strength"})
            bits = payload["estimated_bits"]
            self.assertIn(type(bits), (int, float))
            self.assertTrue(math.isfinite(bits))
            self.assertGreaterEqual(bits, 0)
            expected = categories[sum(bits >= boundary for boundary in (20, 40, 60, 80))]
            self.assertEqual(payload["strength"], expected)
            return bits

        for password in ("a", "a" * 100, " ", " leading and trailing ", SECRET_FIXTURE):
            with self.subTest(length=len(password)):
                assess(password)
        self.assertLess(assess("password"), assess("x7K!P2_qT9#mV4+eR6-z"))

        for password in ("", "a" * 101, "café", "a\x00b", "a\nb", "\x7f", None, 123, True):
            with self.subTest(password=repr(password)):
                self.problem(self.json_post(ASSESS, {"password": password}),
                             400, "INVALID_PASSWORD")
        for body in (b"{}", b'{"password":"a","password":"b"}',
                     b'{"password":"a","extra":true}', b'["a"]'):
            self.problem(self.post(ASSESS, body), 400, "INVALID_REQUEST")


class StartupTests(unittest.TestCase):
    def test_configuration(self):
        for name, value in (
            ("APP_API_TOKEN", None), ("APP_API_TOKEN", ""),
            ("APP_API_TOKEN", "invalid test token"), ("APP_API_TOKEN", "X" * 257),
            ("APP_PORT", ""), ("APP_PORT", "0"), ("APP_PORT", "65536"),
            ("APP_PORT", "-1"), ("APP_PORT", "8080x"),
        ):
            with self.subTest(variable=name, value=value):
                env = server_env()
                if value is None:
                    env.pop(name)
                else:
                    env[name] = value
                result = subprocess.run([BINARY, "serve"], env=env, stdin=subprocess.DEVNULL,
                                        capture_output=True, text=True, timeout=3)
                self.assertGreater(result.returncode, 0)
                self.assertTrue(result.stderr.strip())
                output = result.stdout + result.stderr
                self.assertNotIn(TOKEN, output)
                if name == "APP_API_TOKEN" and value:
                    self.assertNotIn(value, output)
                for marker in SANITIZER_MARKERS:
                    self.assertNotIn(marker, output)

    def test_lifecycle(self):
        for sig in (signal.SIGINT, signal.SIGTERM):
            with self.subTest(signal=sig):
                server = Server()
                try:
                    server.start()
                    self.assertEqual(server.request("GET", "/ready")[0], 200)
                finally:
                    server.stop(sig)


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("Usage: test_http.py <passgen executable> <version> <suite>")
    BINARY, VERSION, suite = sys.argv[1:]
    case = StartupTests if suite in ("configuration", "lifecycle") else HttpTests
    tests = unittest.TestSuite([case("test_" + suite)])
    result = unittest.TextTestRunner(verbosity=2).run(tests)
    sys.exit(0 if result.wasSuccessful() else 1)

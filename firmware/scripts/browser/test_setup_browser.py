"""Real-browser smoke tests for the built WiFi setup page, without a board.

Run from the repository root after installing the browser:

    python -m playwright install chromium
    python -m unittest discover -s firmware/scripts/browser -v
"""

import json
import pathlib
import re
import sys
import threading
import unittest
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlparse

ROOT = pathlib.Path(__file__).resolve().parents[3]
FIRMWARE = ROOT / "firmware"
sys.path.insert(0, str(FIRMWARE / "scripts" / "build"))

import web_pages

PAGES = web_pages.build(
    FIRMWARE / "web",
    web_pages.firmware_values(FIRMWARE),
)
HOME = {"ssid": "Home", "rssi": -48, "secure": True}
OPEN = {"ssid": "Open", "rssi": -55, "secure": False}


class BoardState:
    def __init__(self):
        self.state = {}
        self.scans = 0
        self.saves = []
        self.reset()

    def reset(self):
        self.state = {
            "reason": "none",
            "reason_ssid": "",
            "scanning": False,
            "networks": [HOME],
        }
        self.scans = 0
        self.saves = []


class FixtureServer(ThreadingHTTPServer, BoardState):
    def __init__(self, address):
        ThreadingHTTPServer.__init__(self, address, Handler)
        BoardState.__init__(self)


class Handler(BaseHTTPRequestHandler):
    def log_message(self, _format, *_args):
        pass

    def send_bytes(self, status, body, content_type, gzipped=False):
        self.send_response(status)
        self.send_header("Content-Type", content_type)
        if gzipped:
            self.send_header("Content-Encoding", "gzip")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def send_json(self, value, status=200):
        self.send_bytes(status, json.dumps(value).encode(), "application/json")

    def do_GET(self):
        parsed = urlparse(self.path)
        if parsed.path in ("/api/setup", "/api/state"):
            self.send_json(self.server.state)
            return
        if parsed.path == "/favicon.ico":
            self.send_bytes(204, b"", "image/x-icon")
            return
        if parsed.path != "/":
            self.send_bytes(404, b"not found", "text/plain")
            return

        query = parse_qs(parsed.query)
        language = query.get("lang", [None])[0]
        if language not in ("en", "nl"):
            language = (
                "nl"
                if self.headers.get("Accept-Language", "").lower().startswith("nl")
                else "en"
            )
        self.send_bytes(
            200, PAGES["setup"][language], "text/html; charset=utf-8", gzipped=True
        )

    def do_POST(self):
        parsed = urlparse(self.path)
        length = int(self.headers.get("Content-Length", "0"))
        raw = self.rfile.read(length).decode()
        form = {
            key: values[0]
            for key, values in parse_qs(raw, keep_blank_values=True).items()
        }

        if parsed.path == "/api/scan":
            self.server.scans += 1
            self.send_json(self.server.state)
            return
        if parsed.path == "/save":
            ssid = form.get("ssid", "")
            password = form.get("pass", "")
            valid_ssid = 1 <= len(ssid.encode()) <= 32
            valid_password = len(password.encode()) <= 63 and (
                not password or len(password.encode()) >= 8
            )
            if valid_ssid and valid_password:
                self.server.saves.append(
                    {"lang": parse_qs(parsed.query).get("lang", ["en"])[0], **form}
                )
                self.send_json({"ok": True})
            else:
                self.send_json({"ok": False}, status=400)
            return
        self.send_bytes(404, b"not found", "text/plain")


class SetupBrowserTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        from playwright.sync_api import sync_playwright

        cls.server = FixtureServer(("127.0.0.1", 0))
        cls.thread = threading.Thread(target=cls.server.serve_forever, daemon=True)
        cls.thread.start()
        cls.base = "http://127.0.0.1:%d" % cls.server.server_port
        cls.playwright = sync_playwright().start()
        cls.browser = cls.playwright.chromium.launch(headless=True)

    @classmethod
    def tearDownClass(cls):
        cls.browser.close()
        cls.playwright.stop()
        cls.server.shutdown()
        cls.server.server_close()
        cls.thread.join(timeout=5)

    def setUp(self):
        self.server.reset()
        self.context = self.browser.new_context(
            viewport={"width": 390, "height": 844},
            is_mobile=True,
            has_touch=True,
            locale="en-US",
        )
        self.page = self.context.new_page()

    def tearDown(self):
        self.context.close()

    def goto_setup(self, language="en"):
        self.page.goto(f"{self.base}/?lang={language}")

    def expect_step(self, step):
        from playwright.sync_api import expect

        expect(self.page.locator(f"#{step}")).to_have_class(
            re.compile(r"(^|\s)current(\s|$)")
        )

    def wait_for_network(self, ssid="Home"):
        self.page.locator("#networks .net", has_text=ssid).wait_for()

    def choose(self, network):
        self.wait_for_network(network["ssid"])
        self.page.locator("#networks .net", has_text=network["ssid"]).click()

    def save_secured(self):
        self.choose(HOME)
        self.expect_step("step-password")
        self.page.fill("#pass", "secret123")
        self.page.click("#pass-next")
        self.expect_step("step-confirm")
        self.page.click("#save")
        self.expect_step("step-done")

    def test_secured_network_save(self):
        self.goto_setup()
        self.save_secured()
        self.assertEqual(len(self.server.saves), 1)
        self.assertEqual(self.server.saves[0]["ssid"], "Home")
        self.assertEqual(self.server.saves[0]["pass"], "secret123")
        self.assertEqual(self.server.saves[0]["lang"], "en")

    def test_open_network_goes_straight_to_confirmation(self):
        self.server.state["networks"] = [OPEN]
        self.goto_setup()
        self.choose(OPEN)
        self.expect_step("step-confirm")
        self.assertEqual(self.page.locator("#sum-pass").inner_text(), "None (open)")
        self.page.click("#save")
        self.expect_step("step-done")
        self.assertEqual(self.server.saves[0]["pass"], "")

    def test_other_network_byte_validation_and_save(self):
        self.server.state["networks"] = []
        self.goto_setup()
        self.page.locator("#networks .net", has_text="Other network").click()
        self.page.fill("#ssid", "a" * 33)
        self.page.click("#other-next")
        self.assertNotEqual(self.page.locator("#ssid-error").inner_text(), "")
        self.expect_step("step-network")

        self.page.fill("#ssid", "a" * 32)
        self.page.click("#other-next")
        self.expect_step("step-password")
        self.page.fill("#pass", "short")
        self.page.click("#pass-next")
        self.assertNotEqual(self.page.locator("#pass-error").inner_text(), "")
        self.expect_step("step-password")

        self.page.fill("#pass", "12345678")
        self.page.click("#pass-next")
        self.expect_step("step-confirm")
        self.page.click("#save")
        self.expect_step("step-done")
        self.assertEqual(self.server.saves[0]["ssid"], "a" * 32)

    def test_language_switch_preserves_each_step_without_a_new_scan(self):
        for step in ("step-network", "step-password", "step-confirm"):
            with self.subTest(step=step):
                self.goto_setup()
                self.wait_for_network()
                if step != "step-network":
                    self.page.locator("#networks .net", has_text="Home").click()
                    self.page.fill("#pass", "secret123")
                    if step == "step-confirm":
                        self.page.click("#pass-next")
                self.expect_step(step)
                self.server.scans = 0
                self.page.click("#lang")
                self.page.wait_for_url("**/?lang=nl")
                self.expect_step(step)
                self.assertEqual(
                    self.page.input_value("#ssid"),
                    "Home" if step != "step-network" else "",
                )
                if step != "step-network":
                    self.assertEqual(self.page.input_value("#pass"), "secret123")
                self.assertEqual(self.server.scans, 0)
                if step == "step-confirm":
                    self.assertEqual(
                        self.page.locator("#sum-pass").inner_text(), "secret123"
                    )

    def test_language_switch_during_a_scan_does_not_start_another_scan(self):
        self.server.state["scanning"] = True
        self.server.state["networks"] = []
        self.goto_setup()
        self.page.locator("#networks .net", has_text="Other network").click()
        self.page.fill("#ssid", "Home")
        self.page.click("#other-next")
        self.expect_step("step-password")
        self.server.scans = 0
        self.page.click("#lang")
        self.page.wait_for_url("**/?lang=nl")
        self.expect_step("step-password")
        self.assertEqual(self.server.scans, 0)

    def test_plain_reload_starts_over(self):
        self.goto_setup()
        self.choose(HOME)
        self.page.fill("#pass", "secret123")
        self.server.scans = 0
        self.page.reload()
        self.expect_step("step-network")
        self.assertEqual(self.page.input_value("#pass"), "")
        self.assertGreaterEqual(self.server.scans, 1)

    def test_error_banners_and_empty_network_message(self):
        for reason in ("no_connect", "auth"):
            with self.subTest(reason=reason):
                self.server.state.update(reason=reason, reason_ssid="Home", networks=[])
                self.goto_setup("nl")
                banner = self.page.locator("#banner")
                banner.wait_for(state="visible")
                self.assertIn("Home", banner.inner_text())
                self.assertNotEqual(self.page.locator("#scan-status").inner_text(), "")


if __name__ == "__main__":
    unittest.main()

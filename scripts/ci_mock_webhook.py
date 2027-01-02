#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
import json
import os
import random
import sys
import time
from http.server import BaseHTTPRequestHandler, HTTPServer

out = sys.argv[1] if len(sys.argv) > 1 else "/tmp/webhooks.jsonl"
mode = os.environ.get("MOCK_MODE", "ok")  # ok|mixed|slow|fail500
slow_min = int(os.environ.get("MOCK_SLOW_MS_MIN", "200"))
slow_max = int(os.environ.get("MOCK_SLOW_MS_MAX", "2000"))
fail_pct = int(os.environ.get("MOCK_FAIL_PCT", "30"))
slow_pct = int(os.environ.get("MOCK_SLOW_PCT", "50"))
random.seed(int(os.environ.get("MOCK_SEED", "42")))


class H(BaseHTTPRequestHandler):
    def do_POST(self):
        n = int(self.headers.get("Content-Length", "0"))
        body = self.rfile.read(n).decode("utf-8", errors="replace")
        rec = {"ts": time.time(), "path": self.path, "body": body, "headers": dict(self.headers)}
        status = 200
        delay_ms = 0
        r = random.randint(1, 100)
        if mode == "slow":
            delay_ms = random.randint(slow_min, slow_max)
        elif mode == "fail500":
            status = 500
        elif mode == "mixed":
            if r <= fail_pct:
                status = 500 if (r % 2 == 0) else 503
            elif r <= fail_pct + slow_pct:
                delay_ms = random.randint(slow_min, slow_max)
        if delay_ms > 0:
            time.sleep(delay_ms / 1000.0)
        rec["response_status"] = status
        rec["delay_ms"] = delay_ms
        with open(out, "a", encoding="utf-8") as f:
            f.write(json.dumps(rec, ensure_ascii=False) + "\n")
        payload = b'{"ok":true}' if status == 200 else b'{"ok":false}'
        self.send_response(status)
        self.send_header("Content-Type", "application/json")
        self.end_headers()
        self.wfile.write(payload)

    def log_message(self, fmt, *args):
        pass


if __name__ == "__main__":
    port = int(sys.argv[2]) if len(sys.argv) > 2 else 8089
    HTTPServer(("127.0.0.1", port), H).serve_forever()

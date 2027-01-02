#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
import json
import sys
from http.server import BaseHTTPRequestHandler, HTTPServer

host = sys.argv[1] if len(sys.argv) > 1 else "127.0.0.1"
port = int(sys.argv[2]) if len(sys.argv) > 2 else 4096
session_id = sys.argv[3] if len(sys.argv) > 3 else "ses_default"
title = sys.argv[4] if len(sys.argv) > 4 else "Test Session"

class H(BaseHTTPRequestHandler):
    def do_GET(self):
        payload = [{"id": session_id, "title": title, "time": {"updated": 4102444800000}}]
        body = json.dumps(payload).encode("utf-8")
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, fmt, *args):
        pass

if __name__ == "__main__":
    HTTPServer((host, port), H).serve_forever()

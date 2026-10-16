#!/usr/bin/env python3
"""Minimal client for the AbletonMCP remote script (127.0.0.1:9877).

Usage: live_mcp.py '<command>' '<params-json>'
Example: live_mcp.py get_session_info '{}'
Each invocation opens a fresh connection and prints the JSON response.
"""

import json
import socket
import sys


def send(command, params):
    sock = socket.create_connection(("127.0.0.1", 9877), timeout=90)
    try:
        sock.sendall(json.dumps({"type": command, "params": params}).encode("utf-8"))
        decoder = json.JSONDecoder()
        buf = ""
        while True:
            data = sock.recv(65536)
            if not data:
                return {"status": "error", "message": "connection closed without response"}
            buf += data.decode("utf-8")
            stripped = buf.lstrip()
            if not stripped:
                continue
            try:
                obj, _ = decoder.raw_decode(stripped)
                return obj
            except ValueError:
                continue
    finally:
        sock.close()


if __name__ == "__main__":
    command = sys.argv[1]
    params = json.loads(sys.argv[2]) if len(sys.argv) > 2 else {}
    print(json.dumps(send(command, params), indent=2))

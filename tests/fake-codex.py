#!/usr/bin/env python3
"""Protocol fixture: no network or user credentials."""
import json
import os
import sys
import time

assert sys.argv[1:] == ["app-server", "--listen", "stdio://"]
initialized = False
reads = 0
for line in sys.stdin:
    message = json.loads(line)
    method = message["method"]
    if method == "initialize":
        assert message["params"]["clientInfo"]["name"] == "codex_pulse"
        # Exercise framing: split the initialize response over two writes.
        sys.stdout.write('{"id":1,'); sys.stdout.flush()
        time.sleep(0.02)
        print('"result":{}}', flush=True)
    elif method == "initialized":
        initialized = True
    elif method == "account/rateLimits/read":
        assert initialized
        reads += 1
        if os.environ.get("PULSE_FAKE_ERROR"):
            print(json.dumps({"id": message["id"], "error": {"code": -32000, "message": "Fixture error"}}), flush=True)
            continue
        payload = {"rateLimits": {"primary": {"usedPercent": 24}}}
        summary = {"availableCount": 3, "credits": None}
        print(json.dumps({"id": message["id"], "result": {**payload, "rateLimitResetCredits": summary}}), flush=True)
        if reads == 1:
            print(json.dumps({"method": "account/rateLimits/updated", "params": payload}), flush=True)
    else:
        raise AssertionError(f"Unexpected method: {method}")

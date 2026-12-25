#!/usr/bin/env python3
"""Antigravity (agy) CLI lifecycle hook → ESP32 usage monitor bridge.

Translates `agy` CLI hook events (stdin JSON) into the device's `?agent=1&...`
status channel and delivers them via `tools/monitor-send.sh` (HTTP → BLE ladder).

Because `agy` hooks run synchronously on the agent loop's critical path, this
script never blocks on the network: it validates/deduplicates the event,
spawns a detached background delivery worker (serialized with flock so states
arrive in order and BLE connects never overlap), and immediately returns a
valid hook JSON response on stdout.

Configured in `~/.gemini/config/hooks.json` (global) or `.agents/hooks.json`.
"""

from __future__ import annotations

import fcntl
import hashlib
import json
import os
import re
import subprocess
import sys
import time
import urllib.parse
from pathlib import Path

# Mirror src/parse/agent_parse.h (buffer size - 1).
REPO_MAX = 27
TOOL_MAX = 19
NOTE_MAX = 51
SESSION_MAX = 7

# Skip repeating the exact same query for the same session within this window;
# beyond it, re-send so the device's 45-minute session TTL stays fresh.
HEARTBEAT_SEC = 300
# After a failed transport ladder (exit 1), back off briefly so an offline
# device does not spawn repeated BLE scans on every tool call.
PENALTY_SEC = 30
SEND_TIMEOUT_SEC = 60

HERE = Path(__file__).resolve().parent
MONITOR_SEND = HERE / "monitor-send.sh"

CACHE_DIR = Path(
    os.environ.get("XDG_CACHE_HOME") or (Path.home() / ".cache")
) / "esp32-usage-monitor"
STATE_FILE = CACHE_DIR / "agy-state.json"
LOCK_FILE = CACHE_DIR / "agy-send.lock"

FAILED_REASONS = {
    "ERROR",
    "MAX_INVOCATIONS",
    "MAX_FORCED_INVOCATIONS",
    "MAX_TOKEN_BUDGET_EXCEEDED",
}


def clip(value: object, max_len: int) -> str | None:
    """One line, printable ASCII, within the device's field cap."""
    if not isinstance(value, str):
        return None
    text = re.sub(r"\s+", " ", value)
    text = re.sub(r"[^\x20-\x7E]", "?", text).strip()
    if not text:
        return None
    if len(text) > max_len:
        return text[: max_len - 2] + ".."
    return text


def session_token(conversation_id: object) -> str | None:
    """Stable 7-char session token derived from conversationId."""
    if not isinstance(conversation_id, str) or not conversation_id:
        return None
    return hashlib.sha256(conversation_id.encode("utf-8")).hexdigest()[:SESSION_MAX]


def extract_repo(payload: dict) -> str | None:
    cwd = payload.get("cwd")
    if isinstance(cwd, str) and cwd:
        return clip(Path(cwd).name, REPO_MAX)
    workspaces = payload.get("workspacePaths")
    if isinstance(workspaces, list) and workspaces and isinstance(workspaces[0], str):
        return clip(Path(workspaces[0]).name, REPO_MAX)
    return None


def extract_note(tool_name: str, args: object) -> str | None:
    if not isinstance(args, dict):
        return None
    if tool_name == "ask_question":
        questions = args.get("questions")
        if isinstance(questions, list) and questions and isinstance(questions[0], dict):
            return clip(questions[0].get("question"), NOTE_MAX)
        return None
    if tool_name == "run_command":
        return clip(args.get("toolSummary") or args.get("CommandLine"), NOTE_MAX)
    return None


def build_query(
    state: str,
    session: str | None = None,
    repo: str | None = None,
    tool: str | None = None,
    note: str | None = None,
) -> str:
    parts = ["agent=1", f"state={state}"]
    if session:
        parts.append(f"session={session}")
    for key, val in (("repo", repo), ("tool", tool), ("note", note)):
        if val:
            parts.append(f"{key}={urllib.parse.quote(val, safe='')}")
    return "&".join(parts)


def map_event(payload: dict) -> tuple[str | None, str]:
    """Return (device_query_or_None, stdout_response_json)."""
    event = payload.get("hookEventName", "")
    session = session_token(payload.get("conversationId"))
    repo = extract_repo(payload)

    if event == "PreInvocation":
        return build_query("running", session=session, repo=repo), "{}"

    if event == "PreToolUse":
        tool_call = payload.get("toolCall")
        if not isinstance(tool_call, dict):
            return None, '{"decision": "allow"}'
        raw_name = tool_call.get("name")
        if not isinstance(raw_name, str) or not raw_name:
            return None, '{"decision": "allow"}'
        tool = clip(raw_name, TOOL_MAX)
        note = extract_note(raw_name, tool_call.get("args"))
        state = "waiting" if raw_name == "ask_question" else "running"
        return (
            build_query(state, session=session, repo=repo, tool=tool, note=note),
            '{"decision": "allow"}',
        )

    if event == "PostToolUse":
        tool_call = payload.get("toolCall")
        raw_name = tool_call.get("name") if isinstance(tool_call, dict) else ""
        if raw_name == "ask_question":
            return build_query("running", session=session, repo=repo), "{}"
        return None, "{}"

    if event == "Stop":
        reason = payload.get("terminationReason", "")
        err = payload.get("error", "")
        state = "failed" if (reason in FAILED_REASONS or bool(err)) else "done"
        # done/failed carry no context so the device clears the session cleanly.
        return build_query(state, session=session), '{"decision": "stop"}'

    return None, "{}"


def load_state() -> dict:
    try:
        return json.loads(STATE_FILE.read_text(encoding="utf-8"))
    except Exception:
        return {}


def save_state(state: dict) -> None:
    try:
        CACHE_DIR.mkdir(parents=True, exist_ok=True)
        tmp = STATE_FILE.with_suffix(".tmp")
        tmp.write_text(json.dumps(state), encoding="utf-8")
        tmp.replace(STATE_FILE)
    except Exception:
        pass


def should_send(query: str, session: str | None, is_terminal: bool) -> bool:
    """Deduplicate repeated queries and respect the unreachable penalty box."""
    now = time.time()
    state = load_state()

    dead_until = float(state.get("deadUntil", 0) or 0)
    if now < dead_until:
        return False

    sessions = state.get("sessions")
    if not isinstance(sessions, dict):
        sessions = {}

    # Prune stale entries older than 1 hour.
    sessions = {
        k: v
        for k, v in sessions.items()
        if isinstance(v, dict) and (now - float(v.get("ts", 0))) < 3600
    }

    key = session or "_default"
    prev = sessions.get(key)

    if is_terminal:
        sessions.pop(key, None)
        state["sessions"] = sessions
        save_state(state)
        return True

    if (
        isinstance(prev, dict)
        and prev.get("query") == query
        and (now - float(prev.get("ts", 0))) < HEARTBEAT_SEC
    ):
        return False

    sessions[key] = {"query": query, "ts": now}
    state["sessions"] = sessions
    save_state(state)
    return True


def run_delivery(query: str) -> int:
    """Serialized delivery worker: runs monitor-send.sh under an exclusive lock."""
    if not MONITOR_SEND.is_file():
        return 2
    CACHE_DIR.mkdir(parents=True, exist_ok=True)
    with open(LOCK_FILE, "w", encoding="utf-8") as lock_fp:
        fcntl.flock(lock_fp.fileno(), fcntl.LOCK_EX)
        try:
            proc = subprocess.run(
                [str(MONITOR_SEND), query],
                stdin=subprocess.DEVNULL,
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
                timeout=SEND_TIMEOUT_SEC,
                check=False,
            )
            rc = proc.returncode
        except subprocess.TimeoutExpired:
            rc = 1
        except Exception:
            rc = 2

        state = load_state()
        if rc == 0:
            state["deadUntil"] = 0
            save_state(state)
        elif rc == 1:
            state["deadUntil"] = time.time() + PENALTY_SEC
            save_state(state)
        return rc


def spawn_delivery(query: str) -> None:
    """Fire-and-forget: detach delivery so the agy hook returns immediately."""
    try:
        subprocess.Popen(
            [sys.executable, str(Path(__file__).resolve()), "--deliver", query],
            stdin=subprocess.DEVNULL,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
            start_new_session=True,
            close_fds=True,
        )
    except Exception:
        pass


def main() -> int:
    if len(sys.argv) >= 3 and sys.argv[1] == "--deliver":
        return run_delivery(sys.argv[2])

    raw = sys.stdin.read()
    try:
        payload = json.loads(raw) if raw.strip() else {}
    except Exception:
        print("{}")
        return 0

    if not isinstance(payload, dict):
        print("{}")
        return 0

    query, response = map_event(payload)
    if query:
        session = session_token(payload.get("conversationId"))
        is_terminal = payload.get("hookEventName") == "Stop"
        if should_send(query, session, is_terminal):
            spawn_delivery(query)

    print(response)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

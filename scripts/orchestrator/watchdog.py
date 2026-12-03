#!/usr/bin/env python3
"""Factory watchdog: poll GitHub and exit as soon as something needs the orchestrator.

Run it in the background from the orchestrator session; its exit wakes the
session with a summary of what changed. State is kept in a JSON file so a
re-armed watchdog only reports new events.

Wakes on: a check run failing or being cancelled on an open PR's head; every
check on a PR's head finishing green; a PR becoming conflicting; a PR opened,
closed, merged, marked ready, or its head moving; master moving; the merge
queue changing; a new open issue. Uses `gh api` (REST) only.

Usage: watchdog.py STATE_FILE [--interval 180] [--max-minutes 110]
"""
from __future__ import annotations

import argparse
import json
import subprocess
import sys
import time
from pathlib import Path

REPO = "quat3d/quat-3d"


def gh(path: str) -> object:
    out = subprocess.run(["gh", "api", path], capture_output=True, text=True, timeout=60)
    if out.returncode != 0:
        raise RuntimeError(f"gh api {path}: {out.stderr.strip()[:200]}")
    return json.loads(out.stdout)


def git_ls_remote(pattern: str) -> list[str]:
    out = subprocess.run(["git", "ls-remote", "origin", pattern], capture_output=True, text=True, timeout=60)
    return sorted(line.split("\t")[1] for line in out.stdout.splitlines() if "\t" in line)


def snapshot() -> dict:
    prs = {}
    for pr in gh(f"repos/{REPO}/pulls?state=open&per_page=100"):
        n = str(pr["number"])
        sha = pr["head"]["sha"]
        detail = gh(f"repos/{REPO}/pulls/{n}")
        runs = gh(f"repos/{REPO}/commits/{sha}/check-runs?per_page=100")["check_runs"]
        checks = {r["name"]: (r["conclusion"] or r["status"]) for r in runs}
        # GitHub clears auto_merge once a PR enters the queue, so a later
        # removal is invisible there; the timeline's last queue event is not.
        queue_event = None
        if not pr["draft"]:
            queued = []
            for page in range(1, 6):  # oldest first; walk to the last page
                events = gh(f"repos/{REPO}/issues/{n}/timeline?per_page=100&page={page}")
                queued += [e for e in events if "merge_queue" in (e.get("event") or "")]
                if len(events) < 100:
                    break
            if queued:
                queue_event = f"{queued[-1]['event']}@{queued[-1].get('created_at', '')}"
        if detail.get("merged") or detail.get("state") == "closed":
            queue_event = None  # GitHub logs a removal when the queue merges a PR
        prs[n] = {
            "queue_event": queue_event,
            "title": pr["title"][:70],
            "sha": sha[:8],
            "draft": pr["draft"],
            "mergeable": detail.get("mergeable_state"),
            "checks": checks,
            "auto_merge": pr.get("auto_merge") is not None,
        }
    issues = [
        str(i["number"])
        for i in gh(f"repos/{REPO}/issues?state=open&per_page=50&sort=created&direction=desc")
        if "pull_request" not in i
    ]
    master = gh(f"repos/{REPO}/commits/master")["sha"][:8]
    return {"prs": prs, "issues": issues, "master": master, "queue": git_ls_remote("refs/heads/gh-readonly-queue/*")}


BAD = {"failure", "cancelled", "timed_out", "action_required", "startup_failure"}
DONE = {"success", "skipped", "neutral"}


def diff(old: dict, new: dict, quiet: frozenset[str] = frozenset()) -> list[str]:
    events: list[str] = []
    if old.get("master") != new["master"]:
        events.append(f"master moved {old.get('master')} -> {new['master']}")
    if old.get("queue") != new["queue"]:
        events.append(f"merge queue now: {[q.split('/')[-1][:30] for q in new['queue']] or 'empty'}")
    old_prs = old.get("prs", {})
    for n, pr in new["prs"].items():
        o = old_prs.get(n)
        if o is None:
            events.append(f"#{n} opened: {pr['title']}")
            continue
        if o["sha"] != pr["sha"] and n not in quiet:
            events.append(f"#{n} new head {pr['sha']}")
        if o["draft"] and not pr["draft"]:
            events.append(f"#{n} marked ready for review")
        qe = pr.get("queue_event") or ""
        if qe.startswith("removed_from_merge_queue") and qe != (o.get("queue_event") or ""):
            events.append(f"#{n} REMOVED from the merge queue ({qe.split('@')[-1][11:16]})")
        if pr["mergeable"] == "dirty" and o.get("mergeable") != "dirty":
            events.append(f"#{n} now conflicts with master")
        for name, state in pr["checks"].items():
            if state in BAD and o["checks"].get(name) != state:
                events.append(f"#{n} check {state}: {name}")
        all_done = pr["checks"] and all(s in DONE for s in pr["checks"].values())
        was_done = o["checks"] and all(s in DONE for s in o["checks"].values()) and o["sha"] == pr["sha"]
        if all_done and not was_done:
            events.append(f"#{n} all checks green @ {pr['sha']}")
    for n in old_prs:
        if n not in new["prs"]:
            events.append(f"#{n} closed or merged")
    # Only numbers above the newest one seen are new: the "50 newest open"
    # window shifts when issues close, which is not an event.
    newest_seen = max((int(i) for i in old.get("issues", [])), default=0)
    for i in new["issues"]:
        if old and int(i) > newest_seen:
            events.append(f"issue #{i} opened")
    return events


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("state")
    ap.add_argument("--interval", type=int, default=180)
    ap.add_argument("--max-minutes", type=int, default=110)
    ap.add_argument("--quiet-pr", action="append", default=[], help="PR whose own pushes are not events (the orchestrator's docs PR)")
    args = ap.parse_args()
    state_path = Path(args.state)
    old = json.loads(state_path.read_text()) if state_path.exists() else {}
    deadline = time.time() + args.max_minutes * 60
    while True:
        try:
            new = snapshot()
        except (RuntimeError, subprocess.TimeoutExpired, json.JSONDecodeError) as err:
            print(f"watchdog: poll failed: {err}", file=sys.stderr)
            time.sleep(args.interval)
            continue
        events = diff(old, new, frozenset(args.quiet_pr)) if old else ["watchdog armed (first snapshot)"]
        state_path.write_text(json.dumps(new))
        if events and old:
            print("WATCHDOG EVENTS:")
            for e in events:
                print(" -", e)
            return 0
        old = new
        if time.time() > deadline:
            print("WATCHDOG: no events before the deadline; re-arm.")
            return 0
        time.sleep(args.interval)


if __name__ == "__main__":
    sys.exit(main())

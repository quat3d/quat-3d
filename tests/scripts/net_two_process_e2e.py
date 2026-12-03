#!/usr/bin/env python3
"""Two-process networking end to end (#507): a host `game` and a client
`game` over loopback, driven and observed through their remote endpoints.

Every other networking test runs inside one process. This one starts two
real games, so it covers the QUAT_HOST / QUAT_JOIN / QUAT_NET_* startup path
and the real frame loop on both ends: client input -> prediction -> the
host's simulation -> snapshots -> the client's correction.

  1. Host: QUAT_HOST=<port>, QUAT_NET_TOKEN, the character demo scene
     (QUAT_CHARACTER=1: the scene whose player character the session drives).
     Client: QUAT_JOIN=127.0.0.1:<port>, the same token. Each has its own
     remote endpoint (QUAT_REMOTE + QUAT_REMOTE_TOKEN).
  2. Wait for the join: the client is in session, the host has one
     authenticated peer and that peer owns the player character (net.status).
  3. Hold W on the client (input.inject_device) until the host's copy of the
     player has moved 1 m, then release. The host simulated the client's
     inputs, so the host moved because the client pressed a key.
  4. Both come to rest: the client's predicted player converges to the
     host's within PLAYER_TOLERANCE_M.
  5. Replication: move a replicated entity on the host (scene.update); the
     client's copy converges to it within REPLICA_TOLERANCE_M.
  6. Negative case: a second client with the wrong token is refused
     ("authentication failed"), and the host is unaffected (one
     authenticated peer, the same player owner, the first client still in
     session).

Steps 3-4 (`prediction`), 5 (`replication`) and 6 (`wrong_token`) are
independent phases after the join: a failure is reported as
"PHASE <name>: FAIL" and the next phase still runs, so one run shows every
broken behaviour.

No sleeps-as-sync: every wait polls an endpoint until a condition holds or a
wall-clock deadline passes. No fixed ports: each is probed free and a game
that cannot bind it is restarted on another (#484). Exit 77 (a ctest skip)
when no Vulkan device or no display exists, as the GPU tests skip; with
QUAT_REQUIRE_GPU=1 (CI) that is a failure instead.

Tolerances (derived, not tuned):
  PLAYER_TOLERANCE_M = 2 * CharacterPredictor::position_tolerance (0.01 m,
    include/engine/net/prediction.hpp). The predictor leaves errors up to
    that tolerance uncorrected, so a resting client may sit 0.01 m from the
    host; the second 0.01 m covers the world-matrix composition on each end.
  REPLICA_TOLERANCE_M = 1 mm. Replicated poses are smoothed exponentially
    toward the last snapshot (ReplicationClient::apply), so the error of a
    resting entity decays geometrically to float precision; 1 mm is far
    above that and far below anything visible.

Usage: net_two_process_e2e.py --game <path to game> --source-dir <repo root>
       net_two_process_e2e.py --self-test
"""

import argparse
import json
import os
import pathlib
import secrets
import shutil
import socket
import subprocess
import sys
import tempfile
import threading
import time

SKIP = 77
PLAYER_TOLERANCE_M = 0.02
REPLICA_TOLERANCE_M = 0.001
MOVE_DISTANCE_M = 1.0
HOLD_FRAMES = 36000  # input.inject_device's limit; released once the host moved
REPLICA_OFFSET_M = 2.0
REPLICA_NAME = "point_warm"  # a named light: replicated, moved by nothing else
STARTUP_S = 180.0  # lavapipe compiles every pipeline on first use
PHASE_S = 60.0
# The host's auth deadline (QUAT_NET_AUTH_TIMEOUT). A client sends its hello
# from its frame loop, and a game on a CPU rasterizer (lavapipe on a CI
# runner) can spend longer than the 5 s default in its first frames. The
# deadline has its own tests (tests/net); this test is about the session.
AUTH_TIMEOUT_S = 120
PORT_ATTEMPTS = 3
NO_DEVICE_MARKERS = (
    "no suitable Vulkan device",
    "no Vulkan devices found",
    "vkCreateInstance failed",
)
NO_DISPLAY_MARKERS = ("No available video device", "x11 not available")


class Skip(Exception):
    """The environment cannot run the test (exit 77)."""


class Failure(Exception):
    """The test ran and failed."""


class RpcError(Exception):
    def __init__(self, code, message):
        super().__init__(f"{code}: {message}")
        self.code = code


# ---- helpers ------------------------------------------------------------


def free_port(kind):
    """A port free for `kind` (SOCK_STREAM / SOCK_DGRAM) on 127.0.0.1 now.

    The game binds it later, so another process may take it first; a game
    that fails to bind is restarted on a fresh port (start_pair)."""
    with socket.socket(socket.AF_INET, kind) as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


def poll(what, deadline_s, probe):
    """Calls probe() until it returns something truthy; Failure on timeout,
    naming `what` and the last value seen."""
    deadline = time.monotonic() + deadline_s
    last = None
    while True:
        last = probe()
        if last:
            return last
        if time.monotonic() > deadline:
            raise Failure(f"timed out after {deadline_s:.0f} s waiting for {what} (last: {last!r})")
        time.sleep(0.05)  # pacing between polls, not synchronisation


def distance(a, b):
    return sum((x - y) ** 2 for x, y in zip(a, b)) ** 0.5


class Rpc:
    """A JSON-RPC 2.0 client for the engine's remote endpoint (one request
    per line, docs/remote-control.md), authenticated with session.hello."""

    def __init__(self, port, token, timeout_s=30.0):
        self.sock = socket.create_connection(("127.0.0.1", port), timeout=timeout_s)
        self.reader = self.sock.makefile("rb")
        self.next_id = 1
        self.call("session.hello", {"token": token})

    def call(self, method, params=None):
        request = {"jsonrpc": "2.0", "id": self.next_id, "method": method}
        if params is not None:
            request["params"] = params
        self.next_id += 1
        self.sock.sendall((json.dumps(request) + "\n").encode())
        while True:
            line = self.reader.readline()
            if not line:
                raise Failure(f"{method}: the endpoint closed the connection")
            reply = json.loads(line)
            if reply.get("id") != request["id"]:
                continue  # a notification
            if "error" in reply:
                raise RpcError(reply["error"].get("code"), reply["error"].get("message"))
            return reply["result"]

    def close(self):
        try:
            self.sock.close()
        except OSError:
            pass


class Game:
    """One `game` process with its log and remote endpoint."""

    def __init__(self, name, args, workdir, env):
        self.name = name
        self.args = args
        self.log_path = pathlib.Path(workdir) / f"{name}.log"
        self.remote_port = free_port(socket.SOCK_STREAM)
        self.token = secrets.token_hex(16)
        self.env = dict(env)
        self.env.update(
            QUAT_REMOTE=str(self.remote_port),
            QUAT_REMOTE_TOKEN=self.token,
            QUAT_REMOTE_TOKEN_FILE=str(pathlib.Path(workdir) / f"{name}.token"),
        )
        self.log = open(self.log_path, "wb")
        self.proc = subprocess.Popen(
            args.game_command, cwd=args.source_dir, env=self.env,
            stdout=self.log, stderr=subprocess.STDOUT)
        self.rpc = None

    def log_text(self):
        self.log.flush()
        return self.log_path.read_text(errors="replace")

    def connect(self, deadline_s):
        """Waits for the remote endpoint; Skip when the game exited because
        there is no Vulkan device or display."""
        def attempt():
            if self.proc.poll() is not None:
                text = self.log_text()
                if any(m in text for m in NO_DEVICE_MARKERS):
                    raise Skip(f"{self.name}: no usable Vulkan device")
                if any(m in text for m in NO_DISPLAY_MARKERS):
                    raise Skip(f"{self.name}: no display")
                raise Failure(f"{self.name} exited with {self.proc.returncode} before its "
                              "remote endpoint came up")
            try:
                self.rpc = Rpc(self.remote_port, self.token)
                return True
            except OSError:
                return False
        poll(f"{self.name}'s remote endpoint on port {self.remote_port}", deadline_s, attempt)

    def call(self, method, params=None):
        return self.rpc.call(method, params)

    def status(self):
        return self.call("net.status")

    def position(self, name):
        listed = self.call("scene.list", {"name_contains": name, "limit": 100})
        for e in listed["entities"]:
            if e["name"] == name:
                return e["world_position"], e["id"]
        raise Failure(f"{self.name}: no entity named {name!r}")

    def stop(self):
        if self.rpc is not None:
            self.rpc.close()
        if self.proc.poll() is None:
            self.proc.terminate()
            try:
                self.proc.wait(timeout=15)
            except subprocess.TimeoutExpired:
                self.proc.kill()
                self.proc.wait(timeout=15)
        self.log.close()


def base_env():
    env = {k: v for k, v in os.environ.items()
           if not (k.startswith("QUAT_HOST") or k.startswith("QUAT_JOIN")
                   or k.startswith("QUAT_NET_") or k.startswith("QUAT_REMOTE"))}
    env.update(QUAT_NO_UI="1", QUAT_NO_AUDIO="1", QUAT_NO_VSYNC="1",
               QUAT_CHARACTER="1", QUAT_WINDOW_SIZE="640x360")
    if sys.platform.startswith("linux"):
        env.setdefault("SDL_VIDEO_DRIVER", "x11")
    return env


def start_host(args, workdir, games, net_token):
    """A host on a free UDP port, retried on another when the bind fails."""
    for attempt in range(PORT_ATTEMPTS):
        port = free_port(socket.SOCK_DGRAM)
        env = base_env()
        env.update(QUAT_HOST=str(port), QUAT_NET_TOKEN=net_token,
                   QUAT_NET_AUTH_TIMEOUT=str(AUTH_TIMEOUT_S))
        host = Game(f"host{attempt}", args, workdir, env)
        games.append(host)
        host.connect(STARTUP_S)
        if host.status()["role"] == "host":
            return host, port
        host.stop()  # offline: its port was taken meanwhile (the log says so)
    raise Failure(f"no host could listen after {PORT_ATTEMPTS} ports")


def start_client(name, args, workdir, games, port, net_token):
    env = base_env()
    env.update(QUAT_JOIN=f"127.0.0.1:{port}", QUAT_NET_TOKEN=net_token)
    client = Game(name, args, workdir, env)
    games.append(client)
    client.connect(STARTUP_S)
    role = client.status()["role"]
    if role != "client":
        raise Failure(f"{name} started as {role!r}, not as a client")
    return client


# ---- the scenario -------------------------------------------------------


def run(args, workdir):
    games = []
    failures = []

    def phase(name, body):
        """Runs one check; a failure is recorded and the next phase still
        runs, so one run shows every broken behaviour (each mutation of #507
        fails its own phase)."""
        try:
            body()
            print(f"PHASE {name}: pass")
        except (Failure, RpcError) as e:
            print(f"PHASE {name}: FAIL: {e}", file=sys.stderr)
            failures.append(name)
        except (KeyError, TypeError, ValueError, OSError) as e:
            # A reply without the expected shape, or a dropped connection:
            # this phase fails, the next ones still run.
            print(f"PHASE {name}: FAIL: {type(e).__name__}: {e}", file=sys.stderr)
            failures.append(name)

    try:
        net_token = secrets.token_hex(8)
        host, port = start_host(args, workdir, games, net_token)
        client = start_client("client", args, workdir, games, port, net_token)

        # 2. The join. Nothing else can run without it.
        def joined():
            c, h = client.status(), host.status()
            return (c, h) if c["in_session"] and h["authenticated"] == 1 \
                and h["player_owner"] is not None else None
        c, h = poll("the client to join and own the player", PHASE_S, joined)
        owner = h["player_owner"]
        print(f"PHASE join: pass (host {h}, client {c})")

        # 3 + 4. Input on the client moves the host's player; at rest, the
        # client's prediction matches the host.
        def prediction():
            start, _ = host.position("player")
            client.call("input.inject_device",
                        {"device": "keyboard", "key": "w", "value": True, "frames": HOLD_FRAMES})
            try:
                poll(f"the host's player to move {MOVE_DISTANCE_M} m", PHASE_S,
                     lambda: distance(host.position("player")[0], start) >= MOVE_DISTANCE_M)
            finally:
                client.call("input.inject_device", {"clear": True, "device": "keyboard"})
            print(f"host player moved {distance(host.position('player')[0], start):.2f} m "
                  "on the client's input")

            def converged():
                hp, cp = host.position("player")[0], client.position("player")[0]
                return distance(hp, cp) <= PLAYER_TOLERANCE_M and (hp, cp)
            hp, cp = poll(f"the client's player within {PLAYER_TOLERANCE_M} m of the host's",
                          PHASE_S, converged)
            print(f"player: host {hp}, client {cp}")
        phase("prediction", prediction)

        # 5. Replication of a host-side change: raise the entity's local
        # position on the host, then the client's copy must follow.
        def replication():
            before, entity = host.position(REPLICA_NAME)
            local = host.call("scene.get", {"entity": entity})["components"]["transform"]["position"]
            raised = [local[0], local[1] + REPLICA_OFFSET_M, local[2]]
            host.call("scene.update", {"entity": entity,
                                       "components": {"transform": {"position": raised}}})
            moved_to = poll(f"the host's {REPLICA_NAME} to move", PHASE_S,
                            lambda: (lambda p: p if distance(p, before) >= REPLICA_OFFSET_M / 2
                                     else None)(host.position(REPLICA_NAME)[0]))
            poll(f"the client's {REPLICA_NAME} to follow the host's", PHASE_S,
                 lambda: distance(client.position(REPLICA_NAME)[0], moved_to)
                 <= REPLICA_TOLERANCE_M)
            print(f"{REPLICA_NAME} replicated to {moved_to}")
        phase("replication", replication)

        # 6. A client with the wrong token is refused; the host is unaffected.
        def wrong_token():
            intruder = start_client("intruder", args, workdir, games, port, "not-" + net_token)
            refused = poll("the wrong-token client to be refused", PHASE_S,
                           lambda: (lambda s: s if s["end_reason"] != 0 else None)(
                               intruder.status()))
            if refused["in_session"] or refused["end_reason_name"] != "authentication failed":
                raise Failure(f"wrong-token client was not refused for its token: {refused}")
            h2, c2 = host.status(), client.status()
            if h2["authenticated"] != 1 or h2["player_owner"] != owner or not c2["in_session"]:
                raise Failure(f"the refused join disturbed the session: host {h2}, client {c2}")
            print(f"wrong token refused: {refused['end_reason_name']}")
        phase("wrong_token", wrong_token)
    except (Failure, RpcError) as e:
        print(f"FAIL (setup or join): {e}", file=sys.stderr)
        failures.append("join")
    finally:
        if failures:
            print(f"FAILED PHASES: {', '.join(failures)}", file=sys.stderr)
            for g in games:
                print(f"---- {g.name} log ({g.log_path}) ----", file=sys.stderr)
                print("\n".join(g.log_text().splitlines()[-200:]), file=sys.stderr)
        for g in games:
            g.stop()
    return 1 if failures else 0


def under_display(argv):
    """Linux without a display: re-run under xvfb-run (one X server for both
    games), or skip when there is none."""
    if not sys.platform.startswith("linux") or os.environ.get("DISPLAY") \
            or os.environ.get("QUAT_E2E_UNDER_XVFB"):
        return None
    xvfb = shutil.which("xvfb-run")
    if xvfb is None:
        raise Skip("no display and no xvfb-run")
    env = dict(os.environ, QUAT_E2E_UNDER_XVFB="1")
    return subprocess.call([xvfb, "-a", "-s", "-screen 0 1280x720x24",
                            sys.executable, *argv], env=env)


# ---- self-test: the driver's own logic, without a game ------------------


def self_test():
    """RPC framing and authentication, polling deadlines and skip detection,
    against an in-process fake endpoint."""
    token = "t0k"
    server = socket.socket()
    server.bind(("127.0.0.1", 0))
    server.listen(1)
    port = server.getsockname()[1]

    def serve():
        conn, _ = server.accept()
        with conn, conn.makefile("rb") as r:
            for line in r:
                req = json.loads(line)
                if req["method"] == "session.hello":
                    ok = req["params"].get("token") == token
                    reply = {"result": {}} if ok else {"error": {"code": -32001, "message": "no"}}
                elif req["method"] == "net.status":
                    conn.sendall(b'{"jsonrpc":"2.0","method":"event"}\n')  # a notification
                    reply = {"result": {"role": "host"}}
                else:
                    reply = {"error": {"code": -32601, "message": "no method"}}
                reply.update(jsonrpc="2.0", id=req["id"])
                conn.sendall((json.dumps(reply) + "\n").encode())
    threading.Thread(target=serve, daemon=True).start()
    rpc = Rpc(port, token)
    assert rpc.call("net.status") == {"role": "host"}, "notifications are skipped"
    try:
        rpc.call("nope")
        raise AssertionError("an error reply raises")
    except RpcError as e:
        assert e.code == -32601
    rpc.close()

    calls = []
    assert poll("x", 5, lambda: calls.append(1) or (len(calls) >= 3 and "done")) == "done"
    try:
        poll("never", 0.2, lambda: None)
        raise AssertionError("poll times out")
    except Failure as e:
        assert "never" in str(e)

    assert free_port(socket.SOCK_DGRAM) > 0 and free_port(socket.SOCK_STREAM) > 0
    assert distance([0, 0, 0], [3, 4, 0]) == 5

    with tempfile.TemporaryDirectory() as d:
        fake = argparse.Namespace(game_command=[sys.executable, "-c",
                                                "print('fatal: no suitable Vulkan device: x')"],
                                  source_dir=d)
        g = Game("nodevice", fake, d, os.environ)
        try:
            g.connect(30)
            raise AssertionError("a game without a device skips")
        except Skip:
            pass
        finally:
            g.stop()
        fake.game_command = [sys.executable, "-c", "raise SystemExit(3)"]
        g = Game("crash", fake, d, os.environ)
        try:
            g.connect(30)
            raise AssertionError("a crash fails")
        except Failure as e:
            assert "exited with 3" in str(e)
        finally:
            g.stop()
    print("self-test passed")
    return 0


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--game", help="the game executable")
    parser.add_argument("--source-dir", help="the repository root (the game's working directory)")
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()
    if args.self_test:
        return self_test()
    if not args.game or not args.source_dir:
        parser.error("--game and --source-dir are required")
    try:
        status = under_display(sys.argv)
        if status is not None:
            return status
        args.game_command = [str(pathlib.Path(args.game).resolve())]
        with tempfile.TemporaryDirectory(prefix="quat-net-e2e-") as workdir:
            return run(args, workdir)
    except Skip as e:
        if os.environ.get("QUAT_REQUIRE_GPU") == "1":
            print(f"FAIL: QUAT_REQUIRE_GPU=1 but the test cannot run: {e}", file=sys.stderr)
            return 1
        print(f"SKIP: {e}")
        return SKIP


if __name__ == "__main__":
    sys.exit(main())

"""Pure logic for tools/modal/gpu_tests.py: arguments, rates and the worst
case of a run, the billing window, the CI artifact choice and the gtest
summary. Imports nothing from Modal, so tests/scripts/modal_gpu_guard_test.py
runs it without network or the client. Who may start a run (the lease
admission over Modal's app list, the token-bucket pacing and the monthly cap)
is tools/modal/admission.py.

The guard protects the owner's monthly Modal allowance (MONTHLY_ALLOWANCE_USD,
resetting on the 1st). Spend is counted over the current billing month,
started a day early (Modal does not document the cycle boundary's time zone,
so the last day of the previous month counts twice rather than not at all).
The cap is --budget-usd, at most MAX_BUDGET_USD: raising it is a reviewed code
change, not a flag.
"""

from __future__ import annotations

import argparse
import dataclasses
import datetime as dt
import re
from collections.abc import Iterable, Mapping, Sequence
from decimal import Decimal, InvalidOperation

UTC = dt.timezone.utc

DEFAULT_GPU = "L4"
# GPUs that run without --allow-gpu: L4 for tests; A10G (Ampere, like the
# owner's RTX 3070) for profiling and timing runs whose numbers must compare.
ALLOWED_GPUS = ("L4", "A10G", "L40S")
DEFAULT_TIMEOUT_S = 600
MIN_TIMEOUT_S = 60
MAX_TIMEOUT_S = 3600
# The owner's Modal plan allowance per billing month. The hard cap leaves
# room for one worst-case run that a session on another machine starts in
# the moment between this run's checks and its launch (an L40S hour, about
# $4.7 with a preemption restart). Raising it is a reviewed code change.
MONTHLY_ALLOWANCE_USD = Decimal("30")
MAX_BUDGET_USD = Decimal("25")
# Modal's billing month is not documented as starting at 00:00 UTC on the
# 1st, so the window starts this much earlier.
MONTH_START_MARGIN = dt.timedelta(days=1)
DEFAULT_BUDGET_USD = Decimal("25")
# The floor of the daily pacing cap: about $25 over a 31-day month. The cap
# grows when earlier days left budget unused (pacing_cap).
DEFAULT_DAILY_BUDGET_USD = Decimal("0.80")
DEFAULT_CPU_CORES = 4.0
DEFAULT_MEMORY_GIB = 8
DEFAULT_FILTER = "Gpu*"
# --capture-frames: a headless scene capture after the tests (ROADMAP S11.3)
# runs the bundle's game for at most this many frames.
MAX_CAPTURE_FRAMES = 600
# --capture-env names only engine settings (no LD_*, PATH, VK_* overrides).
CAPTURE_ENV_NAME = re.compile(r"QUAT_[A-Z0-9_]+")
# Set by the runner itself; a --capture-env may not replace them.
CAPTURE_ENV_RESERVED = ("QUAT_HEADLESS", "QUAT_MAX_FRAMES", "QUAT_SCREENSHOT")
# Container start and image pull are billed but not covered by the timeout.
STARTUP_ALLOWANCE_S = 180
# Apps stopped this recently may be only partly in the billing report.
REPORT_LAG = dt.timedelta(hours=1)
# The month's check always counts at least this much as not yet reported:
# runs whose apps the app list no longer shows (it keeps recently stopped
# apps only) while the report still lags.
LAG_RESERVE_MIN_USD = Decimal("0.50")
# Runs whose bundles may be executed: CI's workflow, on these events.
CI_WORKFLOW_PATH = ".github/workflows/ci.yml"
TRUSTED_EVENTS = ("push", "pull_request", "merge_group")
# The job that packs and uploads the bundle: linux-tests on the full tier,
# linux-build on the pull-request tier (ci.yml).
UPLOADER_JOBS = ("Linux tests", "Linux build")
# The longest a billing report request may span (Modal: daily reports up to 31 days).
REPORT_MAX_SPAN = dt.timedelta(days=31)
ARTIFACT_PREFIX = "linux-gpu-tests-"

# Floors under the fetched rates (USD per hour, Modal's published rates,
# 2026-12): a fetched rate can only raise the estimate. Also used when
# `modal billing rates` can't be read.
FALLBACK_GPU_HOUR_USD = {
    "T4": Decimal("0.60"),
    "L4": Decimal("0.80"),
    "A10G": Decimal("1.10"),
    "L40S": Decimal("1.95"),
    "A100-40GB": Decimal("2.10"),
    "A100-80GB": Decimal("2.50"),
    "H100": Decimal("3.95"),
}
FALLBACK_CPU_CORE_HOUR_USD = Decimal("0.05")
FALLBACK_MEM_GIB_HOUR_USD = Decimal("0.01")


class GuardError(Exception):
    """A refusal the entrypoint prints and exits on."""


def parse_args(argv: Sequence[str]) -> argparse.Namespace:
    p = argparse.ArgumentParser(
        prog="gpu_tests.py",
        description="Run engine_tests' GPU suite on a Modal GPU "
        "(docs/DEVELOPMENT.md, 'Real GPU on Modal').",
    )
    src = p.add_mutually_exclusive_group()
    src.add_argument("--bundle", help="local gpu-tests.tar (scripts/pack-gpu-tests.sh)")
    src.add_argument("--run-id", type=int, help="CI run whose linux-gpu-tests artifact to use")
    src.add_argument("--branch", help="newest linux-gpu-tests artifact of this branch")
    p.add_argument("--gpu", default=DEFAULT_GPU,
                   help="Modal GPU type: L4 (default, tests), A10G (profiling), L40S")
    p.add_argument("--allow-gpu", action="store_true",
                   help="required for any GPU other than L4, A10G or L40S")
    p.add_argument("--timeout", type=int, default=DEFAULT_TIMEOUT_S,
                   help=f"function timeout in seconds ({MIN_TIMEOUT_S}-{MAX_TIMEOUT_S})")
    p.add_argument("--budget-usd", type=Decimal, default=DEFAULT_BUDGET_USD,
                   help="cap on this billing month's spend including this run "
                   f"(at most {MAX_BUDGET_USD})")
    p.add_argument("--daily-budget-usd", type=Decimal, default=DEFAULT_DAILY_BUDGET_USD,
                   help="floor of today's pacing cap: max(this, the month's remaining "
                   "budget / days left)")
    p.add_argument("--filter", default=DEFAULT_FILTER, help="gtest filter (default Gpu*)")
    p.add_argument("--no-validation", action="store_true",
                   help="run without the Khronos validation layer")
    p.add_argument("--capture-frames", type=int, default=0,
                   help="after the tests, run the bundle's game in headless present mode "
                   "(QUAT_HEADLESS=1) for this many frames and fetch the last frame as PPM "
                   f"(1-{MAX_CAPTURE_FRAMES}; default 0: no capture)")
    p.add_argument("--capture-env", action="append", default=[], metavar="QUAT_X=VALUE",
                   help="an engine setting for the capture (repeatable), e.g. "
                   "QUAT_SCENE=assets/scenes/gi_room.json")
    p.add_argument("--capture-out", default="modal-capture.ppm",
                   help="where the captured frame is written (default modal-capture.ppm)")
    p.add_argument("--also-run-disabled", action="store_true",
                   help="also run DISABLED_ tests the filter names (GPU timings)")
    p.add_argument("--screenshots", metavar="DIR",
                   help="instead of the tests, render CI's screenshot suite headless "
                   "(scripts/ci-screenshots.sh, HEADLESS=1) and write it to DIR/screenshots")
    p.add_argument("--scenes", default="",
                   help="with --screenshots: only these scenes (space-separated)")
    p.add_argument("--determinism", default="",
                   help="with --screenshots: render these scenes (space-separated) a second "
                   "time and require byte-identical frames (CI's full tier, #128)")
    p.add_argument("--assets-from", metavar="CHECKOUT",
                   help="with --screenshots: bake this checkout's showcase assets into a "
                   "cached image layer (they are not in the bundle)")
    p.add_argument("--dry-run", action="store_true",
                   help="check the budget and the bundle, launch nothing")
    p.add_argument("--spend", action="store_true",
                   help="print this billing month's spend and exit")
    args = p.parse_args(list(argv))
    validate_args(args)
    return args


def validate_args(args: argparse.Namespace) -> None:
    gpu = args.gpu.upper()
    if ":" in gpu:
        raise GuardError(f"--gpu {args.gpu}: one GPU per run (no ':<count>')")
    if gpu not in ALLOWED_GPUS and not args.allow_gpu:
        raise GuardError(f"--gpu {args.gpu}: only {', '.join(ALLOWED_GPUS)} run "
                         "without --allow-gpu")
    args.gpu = gpu
    if not MIN_TIMEOUT_S <= args.timeout <= MAX_TIMEOUT_S:
        raise GuardError(
            f"--timeout {args.timeout}: must be {MIN_TIMEOUT_S}-{MAX_TIMEOUT_S} seconds")
    if not args.budget_usd.is_finite() or args.budget_usd <= 0:
        raise GuardError(f"--budget-usd {args.budget_usd}: must be a positive amount")
    if args.budget_usd > MAX_BUDGET_USD:
        raise GuardError(f"--budget-usd {args.budget_usd}: above the hard cap ${MAX_BUDGET_USD} "
                         f"(allowance ${MONTHLY_ALLOWANCE_USD} a month); "
                         "raising it is a code change in tools/modal/gpu_guard.py")
    daily = args.daily_budget_usd
    if not daily.is_finite() or daily <= 0 or daily > args.budget_usd:
        raise GuardError(f"--daily-budget-usd {daily}: must be positive and at most "
                         f"--budget-usd ({args.budget_usd})")
    for flag, value in (("--scenes", args.scenes), ("--determinism", args.determinism)):
        if value and not re.fullmatch(r"[A-Za-z0-9_ .-]+", value):
            raise GuardError(f"{flag} {value!r}: unexpected characters")
    if not re.fullmatch(r"[A-Za-z0-9_*?.:/\-]+", args.filter):
        raise GuardError(f"--filter {args.filter!r}: unexpected characters")
    if not 0 <= args.capture_frames <= MAX_CAPTURE_FRAMES:
        raise GuardError(f"--capture-frames {args.capture_frames}: must be 0-{MAX_CAPTURE_FRAMES}")
    args.capture_env = parse_capture_env(args.capture_env)
    if args.capture_env and not args.capture_frames:
        raise GuardError("--capture-env needs --capture-frames")


def parse_capture_env(items: Sequence[str]) -> dict[str, str]:
    """--capture-env QUAT_X=VALUE words as a dict: engine settings only, none
    of the ones the runner sets itself, printable values."""
    env: dict[str, str] = {}
    for item in items:
        name, sep, value = item.partition("=")
        if not sep or not CAPTURE_ENV_NAME.fullmatch(name):
            raise GuardError(f"--capture-env {item!r}: expected QUAT_<NAME>=<value>")
        if name in CAPTURE_ENV_RESERVED:
            raise GuardError(f"--capture-env {name}: set by the runner itself")
        if not value.isprintable():
            raise GuardError(f"--capture-env {name}: the value has control characters")
        env[name] = value
    return env


def gtest_args(args: argparse.Namespace) -> list[str]:
    """engine_tests' arguments after the binary, as the container runs it."""
    out = [f"--gtest_filter={args.filter}", "--require-gpu"]
    if not args.no_validation:
        out.append("--validation")
    # gtest skips DISABLED_ tests even when the filter names them.
    if args.also_run_disabled:
        out.append("--gtest_also_run_disabled_tests")
    return out


@dataclasses.dataclass(frozen=True)
class Rates:
    gpu_hour: Decimal
    cpu_core_hour: Decimal
    mem_gib_hour: Decimal
    source: str


def _decimal(value: object) -> Decimal | None:
    try:
        d = Decimal(str(value))
    except (InvalidOperation, ValueError):
        return None
    return d if d.is_finite() and d >= 0 else None


def _at_least(fetched: Decimal | None, floor: Decimal | None) -> Decimal | None:
    if fetched is None:
        return floor
    return fetched if floor is None else max(fetched, floor)


def rates_for(gpu: str, table: Mapping[str, object] | None) -> Rates:
    """Rates for one GPU from `modal billing rates` (keys such as
    gpu_hour_cost_l4). Each rate is at least its published fallback, so a
    missing, zero or mis-scaled fetched value can only make the estimate
    more conservative. A GPU with neither is refused."""
    key = "gpu_hour_cost_" + gpu.lower().replace("-", "_")
    table = table or {}
    fetched = (_decimal(table.get(key)), _decimal(table.get("cpu_hour_cost")),
               _decimal(table.get("mem_gib_hour_cost")))
    gpu_rate = _at_least(fetched[0], FALLBACK_GPU_HOUR_USD.get(gpu.upper()))
    if gpu_rate is None:
        raise GuardError(f"no rate known for GPU {gpu}: cannot estimate the cost")
    return Rates(
        gpu_hour=gpu_rate,
        cpu_core_hour=_at_least(fetched[1], FALLBACK_CPU_CORE_HOUR_USD),
        mem_gib_hour=_at_least(fetched[2], FALLBACK_MEM_GIB_HOUR_USD),
        source="modal billing rates" if None not in fetched else "fallback constants",
    )


def hourly_usd(rates: Rates, cpu_cores: float, memory_gib: float) -> Decimal:
    return (rates.gpu_hour + rates.cpu_core_hour * Decimal(str(cpu_cores))
            + rates.mem_gib_hour * Decimal(str(memory_gib)))


def estimate_usd(rates: Rates, timeout_s: int, cpu_cores: float, memory_gib: float) -> Decimal:
    """Worst case: GPU, CPU and memory (which the function caps at the
    requested amounts) billed for the whole timeout plus start-up. Modal
    restarts a preempted function whatever `retries` says, but with
    `max_containers=1` the restart replaces the container, and the client
    deadline (timeout + start-up) cancels the call either way, so a restart
    stays inside the same wall-clock bound (review of #406, B2)."""
    hours = Decimal(timeout_s + STARTUP_ALLOWANCE_S) / Decimal(3600)
    return (hourly_usd(rates, cpu_cores, memory_gib) * hours).quantize(Decimal("0.0001"))


def month_window_start(now: dt.datetime) -> dt.datetime:
    """Start of the spend window: the 1st of the current UTC month, minus
    MONTH_START_MARGIN. A run is charged to the month it starts in; one
    that straddles midnight on the 1st is also seen by the next month's
    checks, through the margin day and the not-yet-reported reserve."""
    now = now.astimezone(UTC)
    first = now.replace(day=1, hour=0, minute=0, second=0, microsecond=0)
    return first - MONTH_START_MARGIN


def report_windows(now: dt.datetime) -> list[tuple[dt.datetime, dt.datetime]]:
    """Whole-day windows of at most REPORT_MAX_SPAN covering the spend window
    up to the end of today (UTC). The report counts only whole intervals, so
    the last window ends at tomorrow's midnight to include today."""
    now = now.astimezone(UTC)
    end = now.replace(hour=0, minute=0, second=0, microsecond=0) + dt.timedelta(days=1)
    windows = []
    start = month_window_start(now)
    while start < end:
        stop = min(start + REPORT_MAX_SPAN, end)
        windows.append((start, stop))
        start = stop
    return windows


def total_cost(items: Iterable[Mapping[str, object]]) -> Decimal:
    total = Decimal(0)
    for item in items:
        cost = _decimal(item.get("cost"))
        if cost is None:
            raise GuardError(f"billing report row without a usable cost: {item!r}")
        total += cost
    return total


def _app_time(app: Mapping[str, object], key: str) -> dt.datetime | None:
    value = app.get(key)
    if not value:
        return None
    try:
        t = dt.datetime.fromisoformat(str(value))
    except ValueError as e:
        raise GuardError(f"modal app list: unreadable {key} {value!r}") from e
    return t if t.tzinfo else t.replace(tzinfo=UTC)






def split_today(rows: Iterable[Mapping[str, object]], now: dt.datetime
                ) -> tuple[Decimal, Decimal]:
    """(the whole window's spend, today's spend) from daily report rows
    (`cost`, `interval_start`); today is the current UTC day."""
    today = now.astimezone(UTC).date()
    total, todays = Decimal(0), Decimal(0)
    for row in rows:
        cost = _decimal(row.get("cost"))
        if cost is None:
            raise GuardError(f"billing report row without a usable cost: {row!r}")
        start = row.get("interval_start")
        if not isinstance(start, dt.datetime):
            raise GuardError(f"billing report row without an interval start: {row!r}")
        total += cost
        if start.astimezone(UTC).date() == today:
            todays += cost
    return total, todays


def days_left_in_month(now: dt.datetime) -> int:
    """Days from today to the end of the UTC month, today included."""
    now = now.astimezone(UTC)
    first_next = (now.replace(day=1) + dt.timedelta(days=32)).replace(day=1)
    return (first_next.date() - now.date()).days


def pacing_cap(monthly_budget: Decimal, spent_before_today: Decimal, now: dt.datetime,
               floor: Decimal) -> Decimal:
    """Today's cap: max(floor, what the month has left / the days left), so
    budget left unused early in the month is not lost at its end. The
    monthly check still applies on top."""
    remaining = max(Decimal(0), monthly_budget - spent_before_today)
    paced = remaining / Decimal(days_left_in_month(now))
    return max(floor, paced).quantize(Decimal("0.0001"))




def check_report_plausible(report_rows: int, apps: Iterable[Mapping[str, object]],
                           now: dt.datetime) -> None:
    """An empty report looks the same as a broken one. Refuse when it is
    empty although an app ran in the spend window, long enough ago for the
    report to have it."""
    if report_rows > 0:
        return
    start = month_window_start(now)
    for app in apps:
        created = _app_time(app, "created_at")
        if created is not None and created >= start and now - created > REPORT_LAG:
            raise GuardError("the billing report is empty but apps ran since "
                             f"{start:%Y-%m-%d}; refusing rather than counting $0")




def check_budget(spend: Decimal, estimate: Decimal, budget: Decimal) -> str:
    """The line to print when the run may start; raises when it may not."""
    if spend + estimate > budget:
        raise GuardError(
            f"refusing to start: this month's spend ${spend:.4f} + this run's "
            f"worst case ${estimate:.4f} exceeds --budget-usd ${budget}")
    return (f"budget ok: spend ${spend:.4f} + worst case ${estimate:.4f} "
            f"<= ${budget} (headroom ${budget - spend - estimate:.4f})")


def pick_artifact(artifacts: Iterable[Mapping[str, object]], run_id: int | None,
                  branch: str | None) -> Mapping[str, object]:
    """The newest unexpired linux-gpu-tests-<attempt> artifact, optionally of
    one run or one branch (default: master). Within a run the highest
    attempt wins. Only runs of this repository's own branches qualify: a
    fork's PR run (head repository != repository) would put untrusted code
    on the owner's GPU, so it is rejected, as is a run naming neither."""
    def attempt(a: Mapping[str, object]) -> int:
        tail = str(a.get("name", ""))[len(ARTIFACT_PREFIX):]
        return int(tail) if tail.isdigit() else -1

    want_branch = None if run_id is not None else (branch or "master")
    candidates = []
    forks = 0
    for a in artifacts:
        run = a.get("workflow_run") or {}
        if not str(a.get("name", "")).startswith(ARTIFACT_PREFIX) or attempt(a) < 0:
            continue
        if a.get("expired"):
            continue
        if run_id is not None and run.get("id") != run_id:
            continue
        if want_branch is not None and run.get("head_branch") != want_branch:
            continue
        head, repo = run.get("head_repository_id"), run.get("repository_id")
        if head is None or repo is None or head != repo:
            forks += 1
            continue
        candidates.append(a)
    if not candidates:
        where = f"run {run_id}" if run_id is not None else f"branch {want_branch}"
        note = f" ({forks} from a fork or unknown repository, refused)" if forks else ""
        raise GuardError(f"no unexpired {ARTIFACT_PREFIX}* artifact for {where}{note}")
    return max(candidates, key=lambda a: (str(a.get("created_at", "")), attempt(a)))


def check_run_provenance(run: Mapping[str, object], jobs: Iterable[Mapping[str, object]],
                         artifact: Mapping[str, object]) -> None:
    """Refuses a bundle unless its run is this repository's CI workflow (not a
    fork's or another repository's), on a trusted event (push to master,
    pull_request or merge_group), the artifact belongs to that run, and the
    job that packed it succeeded."""
    run_id = run.get("id")
    if run_id is None or (artifact.get("workflow_run") or {}).get("id") != run_id:
        raise GuardError(f"artifact {artifact.get('id')} does not belong to run {run_id}")
    head = (run.get("head_repository") or {}).get("id")
    repo = (run.get("repository") or {}).get("id")
    if head is None or repo is None or head != repo:
        raise GuardError(f"run {run_id} is not from this repository's own branches "
                         f"(head repository {head}, repository {repo})")
    if run.get("path") != CI_WORKFLOW_PATH:
        raise GuardError(f"run {run_id} is not {CI_WORKFLOW_PATH} ({run.get('path')!r})")
    event = run.get("event")
    if event not in TRUSTED_EVENTS:
        raise GuardError(f"run {run_id}: event {event!r} is not one of {TRUSTED_EVENTS}")
    if event == "push" and run.get("head_branch") != "master":
        raise GuardError(f"run {run_id}: push to {run.get('head_branch')!r}, not master")
    by_prefix = {}
    for job in jobs:
        name = str(job.get("name", ""))
        for prefix in UPLOADER_JOBS:
            if name.startswith(prefix):
                by_prefix[prefix] = job.get("conclusion")
    uploader = next((p for p in UPLOADER_JOBS
                     if by_prefix.get(p) not in (None, "skipped")), None)
    if uploader is None:
        raise GuardError(f"run {run_id}: no job that packs the bundle ran")
    if by_prefix[uploader] != "success":
        raise GuardError(f"run {run_id}: {uploader!r} job concluded "
                         f"{by_prefix[uploader]!r}, not success")


def slang_pin(action_yml: str) -> tuple[str, str]:
    """(version, linux SHA-256) of the Slang release CI pins in
    .github/actions/setup-build/action.yml, so the runtime image's slangc
    (the shader hot-reload tests) is the one CI compiles with."""
    def default(key: str) -> str:
        m = re.search(rf"^  {key}:\n(?:    .*\n)*?    default: (\S+)$", action_yml, re.M)
        if not m:
            raise GuardError(f"setup-build/action.yml: no default for {key}")
        return m.group(1)

    version, sha = default("slang-version"), default("slang-sha256-linux")
    if not re.fullmatch(r"\d+\.\d+(\.\d+)?", version) or not re.fullmatch(r"[0-9a-f]{64}", sha):
        raise GuardError(f"setup-build/action.yml: unexpected Slang pin {version} {sha}")
    return version, sha


_RESULT = re.compile(r"^\[\s+(OK|FAILED|SKIPPED)\s+\]\s+(\S+?\.\S+?)(?:\s+\(\d+ ms\))?$")
# gtest's closing line; a process that crashed or aborted never prints it.
_FOOTER = re.compile(r"^\[==========\] (\d+) tests? from \d+ test suites? ran\.")
_VALIDATION = re.compile(r"Vulkan validation error")


@dataclasses.dataclass
class Summary:
    passed: list[str] = dataclasses.field(default_factory=list)
    failed: list[str] = dataclasses.field(default_factory=list)
    skipped: list[str] = dataclasses.field(default_factory=list)
    validation_errors: int = 0
    ran: int | None = None  # gtest's closing count; None when it never printed one

    def line(self) -> str:
        return (f"{len(self.passed)} passed, {len(self.failed)} failed, "
                f"{len(self.skipped)} skipped, {self.validation_errors} validation error line(s)")


def summarize_gtest(output: str) -> Summary:
    """Per-test results from gtest's console output. A test listed twice
    (the final FAILED recap) counts once."""
    s = Summary()
    seen: dict[str, str] = {}
    for raw in output.splitlines():
        line = raw.rstrip()
        if _VALIDATION.search(line):
            s.validation_errors += 1
        f = _FOOTER.match(line)
        if f:
            s.ran = int(f.group(1))
        m = _RESULT.match(line)
        if m and m.group(2) not in seen:
            seen[m.group(2)] = m.group(1)
    for name, status in seen.items():
        {"OK": s.passed, "FAILED": s.failed, "SKIPPED": s.skipped}[status].append(name)
    return s


def count_listed_tests(listing: str, include_disabled: bool = False) -> int | None:
    """The number of tests `--gtest_list_tests` printed that gtest will run
    (DISABLED_ suites and tests are listed but run only with
    `include_disabled`, i.e. --also-run-disabled), or None when the
    listing is not gtest's (the command failed). The listing is suite lines
    ("Suite.") followed by indented test lines; parameterised ones carry a
    "  # GetParam() = ..." comment."""
    count, suite_disabled, saw_suite = 0, False, False
    for raw in listing.splitlines():
        if not raw.strip():
            continue
        if not raw.startswith(" "):
            name = raw.split("#", 1)[0].strip()
            if not name.endswith("."):
                return None
            saw_suite = True
            suite_disabled = name.startswith("DISABLED_") or "/DISABLED_" in name
            continue
        if not saw_suite:
            return None
        test = raw.split("#", 1)[0].strip()
        if include_disabled or (not suite_disabled and not test.startswith("DISABLED_")):
            count += 1
    return count if saw_suite else None

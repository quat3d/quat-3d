"""Pure logic for tools/modal/gpu_tests.py: arguments, the cost guard, the
CI artifact choice and the gtest summary. Imports nothing from Modal, so
tests/scripts/modal_gpu_tests_test.py runs it without network or the client.
"""

from __future__ import annotations

import argparse
import dataclasses
import datetime as dt
import re
from collections.abc import Iterable, Mapping, Sequence
from decimal import Decimal, InvalidOperation

DEFAULT_GPU = "L4"
# GPUs that run without --allow-gpu: L4 for tests; A10G (Ampere, like the
# owner's RTX 3070) for profiling and timing runs whose numbers must compare.
ALLOWED_GPUS = ("L4", "A10G", "L40S")
DEFAULT_TIMEOUT_S = 600
MIN_TIMEOUT_S = 60
MAX_TIMEOUT_S = 3600
DEFAULT_BUDGET_USD = Decimal("25")
DEFAULT_CPU_CORES = 4.0
DEFAULT_MEMORY_GIB = 8
DEFAULT_FILTER = "Gpu*"
# Container start and image pull are billed but not covered by the timeout.
STARTUP_ALLOWANCE_S = 180
ARTIFACT_PREFIX = "linux-gpu-tests-"

# Used when `modal billing rates` can't be read: USD per hour, rounded up
# from Modal's published rates (2026-12).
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
                   help="refuse if this month's spend plus the estimate exceeds this")
    p.add_argument("--filter", default=DEFAULT_FILTER, help="gtest filter (default Gpu*)")
    p.add_argument("--no-validation", action="store_true",
                   help="run without the Khronos validation layer")
    p.add_argument("--dry-run", action="store_true",
                   help="check the budget and the bundle, launch nothing")
    p.add_argument("--spend", action="store_true",
                   help="print this month's workspace spend and exit")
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
    if not re.fullmatch(r"[A-Za-z0-9_*?.:/\-]+", args.filter):
        raise GuardError(f"--filter {args.filter!r}: unexpected characters")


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


def rates_for(gpu: str, table: Mapping[str, object] | None) -> Rates:
    """Rates for one GPU from `modal billing rates` (keys such as
    gpu_hour_cost_l4), each missing or malformed one replaced by its
    conservative fallback."""
    key = "gpu_hour_cost_" + gpu.lower().replace("-", "_")
    table = table or {}
    gpu_rate = _decimal(table.get(key))
    cpu_rate = _decimal(table.get("cpu_hour_cost"))
    mem_rate = _decimal(table.get("mem_gib_hour_cost"))
    fallback_gpu = FALLBACK_GPU_HOUR_USD.get(gpu.upper())
    if gpu_rate is None and fallback_gpu is None:
        raise GuardError(f"no rate known for GPU {gpu}: cannot estimate the cost")
    complete = None not in (gpu_rate, cpu_rate, mem_rate)
    return Rates(
        gpu_hour=gpu_rate if gpu_rate is not None else fallback_gpu,
        cpu_core_hour=cpu_rate if cpu_rate is not None else FALLBACK_CPU_CORE_HOUR_USD,
        mem_gib_hour=mem_rate if mem_rate is not None else FALLBACK_MEM_GIB_HOUR_USD,
        source="modal billing rates" if complete else "fallback constants",
    )


def estimate_usd(rates: Rates, timeout_s: int, cpu_cores: float, memory_gib: float) -> Decimal:
    """Worst case: every resource billed for the whole timeout plus start-up."""
    hours = Decimal(timeout_s + STARTUP_ALLOWANCE_S) / Decimal(3600)
    per_hour = (rates.gpu_hour + rates.cpu_core_hour * Decimal(str(cpu_cores))
                + rates.mem_gib_hour * Decimal(str(memory_gib)))
    return (per_hour * hours).quantize(Decimal("0.0001"))


def month_bounds(now: dt.datetime) -> tuple[dt.datetime, dt.datetime]:
    """[first of this month, first of next month) in UTC. The report only
    covers whole intervals, so the end must lie past today."""
    now = now.astimezone(dt.timezone.utc)
    start = now.replace(day=1, hour=0, minute=0, second=0, microsecond=0)
    end = start.replace(year=start.year + 1, month=1) if start.month == 12 \
        else start.replace(month=start.month + 1)
    return start, end


def total_cost(items: Iterable[Mapping[str, object]]) -> Decimal:
    total = Decimal(0)
    for item in items:
        cost = _decimal(item.get("cost"))
        if cost is None:
            raise GuardError(f"billing report row without a usable cost: {item!r}")
        total += cost
    return total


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
    attempt wins."""
    def attempt(a: Mapping[str, object]) -> int:
        tail = str(a.get("name", ""))[len(ARTIFACT_PREFIX):]
        return int(tail) if tail.isdigit() else -1

    want_branch = None if run_id is not None else (branch or "master")
    candidates = []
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
        candidates.append(a)
    if not candidates:
        where = f"run {run_id}" if run_id is not None else f"branch {want_branch}"
        raise GuardError(f"no unexpired {ARTIFACT_PREFIX}* artifact for {where}")
    return max(candidates, key=lambda a: (str(a.get("created_at", "")), attempt(a)))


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
_VALIDATION = re.compile(r"Vulkan validation error")


@dataclasses.dataclass
class Summary:
    passed: list[str] = dataclasses.field(default_factory=list)
    failed: list[str] = dataclasses.field(default_factory=list)
    skipped: list[str] = dataclasses.field(default_factory=list)
    validation_errors: int = 0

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
        m = _RESULT.match(line)
        if m and m.group(2) not in seen:
            seen[m.group(2)] = m.group(1)
    for name, status in seen.items():
        {"OK": s.passed, "FAILED": s.failed, "SKIPPED": s.skipped}[status].append(name)
    return s

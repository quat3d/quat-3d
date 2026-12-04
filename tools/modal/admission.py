"""Admission control for Modal GPU runs: who may start, given what is already
running and what has been spent. Pure logic, like gpu_guard (no Modal import),
so tests/scripts/modal_admission_test.py drives it with fake app lists.

Modal's own app list is the shared lease table (review of #406, B2). Every
run's app is named `quat-gpu-tests-<gpu>-t<timeout>` (app_name), so any
client, on any machine, can price a live run without a ledger:

- **Reserve.** A live run reserves its worst case: its GPU, CPU and memory
  billed for the whole timeout plus start-up (gpu_guard.estimate_usd). The
  client deadline cancels the call at that point and `max_containers=1`
  means a preemption restart replaces the container inside the same
  deadline, so there is no x2 factor for restarts. A live app with any
  other name refuses every run (fail closed: it can't be priced).
- **Verify after acquiring.** A run first checks (precheck), then creates
  its app (`app.run()`: the app exists, no container yet, $0), lists the
  apps again and calls verify() with its own app id. The live runs are
  ordered by (created_at, app_id); a run is admitted only if it and every
  run ordered before it fit the caps together, and their number fits
  MAX_CONCURRENT. Otherwise it leaves `app.run()`, which stops the app at
  about $0, and falls back. An earlier run never yields to a later one, so
  there is no livelock, and the admitted set never exceeds the caps
  whatever the timing of the two checks.
- **Reconcile per app.** The billing report lags and has daily rows per
  object (`object_id` = the app id). A stopped app the report doesn't have
  yet counts for its lifetime at its GPU's rate (the dearest known GPU for an
  unrecognised name); within REPORT_LAG of stopping, an app with a partial row
  counts for whichever is larger.
- **Pace with a token bucket**, not a UTC day: the bucket holds at most
  BURST_USD (or one run's reservation, if larger) and refills at the day's
  pacing cap / 24 per hour (gpu_guard.pacing_cap: the month's remaining
  budget over its remaining days, never less than --daily-budget-usd). Every
  run of the last BUCKET_HORIZON draws its cost when it starts; a run is
  admitted if the bucket stays >= 0 after its reservation. The GPU path is
  spread over the day instead of going to the first runs after 00:00 UTC.
- **The month** keeps its hard cap: the report, the not-yet-reported cost of
  the listed apps (at least LAG_RESERVE_MIN_USD, for runs from sessions whose
  apps the list no longer shows) and the reservations must fit the budget.
"""

from __future__ import annotations

import dataclasses
import datetime as dt
import re
from collections.abc import Callable, Iterable, Mapping, Sequence
from decimal import Decimal

import gpu_guard as guard

UTC = dt.timezone.utc
APP_PREFIX = "quat-gpu-tests-"
_APP_NAME = re.compile(r"^quat-gpu-tests-([a-z0-9][a-z0-9-]*?)-t(\d{2,4})$")
# At most this many runs live at once (each holds one GPU container).
MAX_CONCURRENT = 3
# The bucket's size: about two screenshot runs' reservations at L4 rates.
BURST_USD = Decimal("0.35")
# Runs older than this have long refilled the bucket.
BUCKET_HORIZON = dt.timedelta(hours=24)
# Modal states of an app that holds or may still start containers.
_STOPPED_STATES = ("stopped",)

_CENT = Decimal("0.0001")


def app_name(gpu: str, timeout_s: int) -> str:
    """The Modal app name a run uses: its GPU and timeout, so other clients
    can price it from the app list."""
    name = f"{APP_PREFIX}{gpu.lower()}-t{timeout_s}"
    if parse_app_name(name) != (gpu.upper(), timeout_s):
        raise guard.GuardError(f"GPU {gpu!r} and timeout {timeout_s} don't make an app name")
    return name


# Apps of the runner before app_name (2026-12): `quat-gpu-tests` (any
# allowed GPU) and `quat-gpu-tests-<gpu>`. A stopped one is priced by its GPU
# (the dearest allowed GPU for the bare name); a live one can't be reserved
# (its timeout is unknown), so it refuses like any other unpriceable app.
_LEGACY = re.compile(r"^quat-gpu-tests(?:-([a-z0-9][a-z0-9-]*?))?$")


def legacy_gpu(name: str) -> str | None:
    """The GPU a legacy run's app name implies: its suffix, or the dearest
    allowed GPU for the bare name; None for any other name."""
    m = _LEGACY.match(name or "")
    if not m or parse_app_name(name) is not None:
        return None
    if m.group(1):
        return m.group(1).upper()
    return max(guard.ALLOWED_GPUS, key=lambda g: guard.FALLBACK_GPU_HOUR_USD.get(g, Decimal(0)))


def parse_app_name(name: str) -> tuple[str, int] | None:
    """(GPU, timeout) from a run's app name, or None for any other app."""
    m = _APP_NAME.match(name or "")
    if not m:
        return None
    timeout = int(m.group(2))
    if not guard.MIN_TIMEOUT_S <= timeout <= guard.MAX_TIMEOUT_S:
        return None
    return m.group(1).upper(), timeout


@dataclasses.dataclass(frozen=True)
class App:
    app_id: str
    name: str
    live: bool
    created: dt.datetime
    stopped: dt.datetime | None


def parse_apps(raw: Iterable[Mapping[str, object]]) -> list[App]:
    """`modal app list --json` rows (app_id, description, state, created_at,
    stopped_at). An unreadable row refuses (GuardError): a lease table that
    can't be read can't admit anyone."""
    apps = []
    for row in raw:
        app_id = str(row.get("app_id") or "")
        created = _time(row, "created_at")
        if not app_id or created is None:
            raise guard.GuardError(f"modal app list: a row without an id or creation time: {row!r}")
        state = str(row.get("state") or "")
        live = state not in _STOPPED_STATES
        stopped = _time(row, "stopped_at")
        if not live and stopped is None:
            stopped = created
        apps.append(App(app_id, str(row.get("description") or ""), live, created, stopped))
    return apps


def _time(row: Mapping[str, object], key: str) -> dt.datetime | None:
    value = row.get(key)
    if not value or value == "None":
        return None
    try:
        t = dt.datetime.fromisoformat(str(value))
    except ValueError as e:
        raise guard.GuardError(f"modal app list: unreadable {key} {value!r}") from e
    return t if t.tzinfo else t.replace(tzinfo=UTC)


@dataclasses.dataclass(frozen=True)
class Pricing:
    """USD per hour by GPU (GPU + the run's CPU and memory), from the fetched
    rates with gpu_guard's floors; `dearest` prices an unrecognised app."""
    hourly: Mapping[str, Decimal]
    dearest: Decimal

    def per_hour(self, gpu: str | None) -> Decimal:
        return self.hourly.get(gpu or "", self.dearest)

    def reservation(self, gpu: str, timeout_s: int) -> Decimal:
        hours = Decimal(timeout_s + guard.STARTUP_ALLOWANCE_S) / Decimal(3600)
        return (self.per_hour(gpu) * hours).quantize(_CENT)


def pricing_from_rates(table: Mapping[str, object] | None, gpus: Iterable[str]) -> Pricing:
    names = {*guard.FALLBACK_GPU_HOUR_USD, *(g.upper() for g in gpus)}
    hourly = {g: guard.hourly_usd(guard.rates_for(g, table), guard.DEFAULT_CPU_CORES,
                                  guard.DEFAULT_MEMORY_GIB) for g in names}
    return Pricing(hourly, max(hourly.values()))


@dataclasses.dataclass(frozen=True)
class Request:
    """The run asking: its GPU and timeout, and its app id once it holds one
    (verify); None for the precheck, which places it after every live run."""
    gpu: str
    timeout_s: int
    app_id: str | None = None


@dataclasses.dataclass(frozen=True)
class Limits:
    budget_usd: Decimal
    daily_floor_usd: Decimal
    max_concurrent: int = MAX_CONCURRENT
    burst_usd: Decimal = BURST_USD


@dataclasses.dataclass(frozen=True)
class Admitted:
    reservation: Decimal
    month_spend: Decimal     # reported + unreported, before any live reservation
    bucket_after: Decimal    # the bucket's level after this run's reservation
    pacing_cap: Decimal      # the day's refill (USD per 24 h)
    ahead: int               # live runs ordered before this one
    lines: list[str]


def _reported_by_object(rows: Iterable[Mapping[str, object]]) -> dict[str, Decimal]:
    by: dict[str, Decimal] = {}
    for row in rows:
        cost = guard._decimal(row.get("cost"))  # noqa: SLF001  (same package of helpers)
        if cost is None:
            raise guard.GuardError(f"billing report row without a usable cost: {row!r}")
        key = str(row.get("object_id") or "")
        by[key] = by.get(key, Decimal(0)) + cost
    return by


def settled_cost(app: App, reported: Decimal, now: dt.datetime, pricing: Pricing) -> Decimal:
    """A stopped app's cost: the report's, unless the report doesn't have it
    yet (its lifetime at its GPU's rate) or may not have all of it (stopped
    within REPORT_LAG: the larger of the two)."""
    assert app.stopped is not None
    gpu = (parse_app_name(app.name) or (legacy_gpu(app.name), 0))[0]
    seconds = max(0.0, (app.stopped - app.created).total_seconds())
    lifetime = pricing.per_hour(gpu) * Decimal(str(seconds)) / Decimal(3600)
    if reported <= 0:
        return lifetime
    if now - app.stopped <= guard.REPORT_LAG:
        return max(reported, lifetime)
    return reported


def bucket_level(draws: Sequence[tuple[dt.datetime, Decimal]], now: dt.datetime,
                 per_hour: Decimal, capacity: Decimal) -> Decimal:
    """The token bucket's level at `now`: full at now - BUCKET_HORIZON,
    refilled at `per_hour` up to `capacity`, each draw taken at its time."""
    start = now - BUCKET_HORIZON
    level, last = capacity, start
    for when, cost in sorted(draws, key=lambda d: d[0]):
        if when < start:
            continue  # refilled long since
        when = min(when, now)
        level = min(capacity, level + per_hour * Decimal((when - last).total_seconds()) / 3600)
        level -= cost
        last = when
    level = min(capacity, level + per_hour * Decimal((now - last).total_seconds()) / 3600)
    return level.quantize(_CENT)


def decide(request: Request, raw_apps: Iterable[Mapping[str, object]],
           report_rows: Sequence[Mapping[str, object]], now: dt.datetime, pricing: Pricing,
           limits: Limits) -> Admitted:
    """Admits `request` or raises GuardError with the reason (see the module
    docstring). `report_rows` are the billing report's daily rows over the
    spend window (gpu_guard.report_windows)."""
    apps = parse_apps(raw_apps)
    strangers = [a for a in apps if a.live and parse_app_name(a.name) is None]
    if strangers:
        raise guard.GuardError("refusing to start while an app this guard can't price is live: "
                               + ", ".join(f"{a.name or '?'} ({a.app_id})" for a in strangers))
    reservation = pricing.reservation(request.gpu.upper(), request.timeout_s)
    live = sorted((a for a in apps if a.live), key=lambda a: (a.created, a.app_id))
    if request.app_id is None:
        ahead = live
    else:
        ids = [a.app_id for a in live]
        if request.app_id not in ids:
            raise guard.GuardError(f"this run's app {request.app_id} is not live in the app list")
        ahead = live[:ids.index(request.app_id)]
    if len(ahead) + 1 > limits.max_concurrent:
        raise guard.GuardError(f"refusing to start: {len(ahead)} run(s) ahead of this one are live "
                               f"(at most {limits.max_concurrent} at once)")
    ahead_reserved = sum((pricing.reservation(*parse_app_name(a.name)) for a in ahead),
                         Decimal(0))

    # The month: the report, what it lacks of the listed apps, the reservations.
    window = guard.month_window_start(now)
    by_object = _reported_by_object(report_rows)
    reported, reported_today = guard.split_today(report_rows, now)
    unreported = Decimal(0)
    draws: list[tuple[dt.datetime, Decimal]] = []
    listed = set()
    for app in apps:
        listed.add(app.app_id)
        if app.live:
            continue
        cost = settled_cost(app, by_object.get(app.app_id, Decimal(0)), now, pricing)
        if app.created >= window:
            unreported += max(Decimal(0), cost - by_object.get(app.app_id, Decimal(0)))
        draws.append((app.created, cost))
    # Today's reported cost of objects the list no longer shows: drawn at the
    # start of the day (the report's resolution), which is conservative.
    day_start = now.astimezone(UTC).replace(hour=0, minute=0, second=0, microsecond=0)
    for row in report_rows:
        obj = str(row.get("object_id") or "")
        start = row.get("interval_start")
        if obj not in listed and isinstance(start, dt.datetime) and \
                start.astimezone(UTC) >= day_start:
            draws.append((day_start, guard._decimal(row.get("cost")) or Decimal(0)))  # noqa: SLF001
    unreported = max(unreported, guard.LAG_RESERVE_MIN_USD)
    month_spend = (reported + unreported).quantize(_CENT)
    lines = [f"this month: reported ${reported:.4f} + not yet reported ${unreported:.4f}; "
             f"{len(ahead)} live run(s) ahead reserve ${ahead_reserved:.4f}"]
    lines.append(guard.check_budget(month_spend + ahead_reserved, reservation, limits.budget_usd))

    # The day: a token bucket.
    cap = guard.pacing_cap(limits.budget_usd, reported - reported_today, now,
                           limits.daily_floor_usd)
    capacity = max(limits.burst_usd, reservation)
    draws += [(a.created, pricing.reservation(*parse_app_name(a.name))) for a in ahead]
    draws.append((now, reservation))
    level = bucket_level(draws, now, cap / 24, capacity)
    if level < 0:
        refill_h = (-level) / (cap / 24)
        raise guard.GuardError(
            f"refusing to start: the pacing bucket (${capacity} at most, refilling ${cap}/day) "
            f"would be ${level} after this run's ${reservation}; about {refill_h:.1f} h to refill")
    lines.append(f"pacing ok: bucket ${level} after this run's reservation ${reservation} "
                 f"(at most ${capacity}, refilling ${cap}/day)")
    return Admitted(reservation, month_spend, level, cap, len(ahead), lines)


def with_deadline(fn: Callable[[], object], seconds: float, what: str) -> object:
    """fn() in a daemon thread, or GuardError after `seconds` (review of #406,
    B3: every Modal call has a client-side deadline). A hung call is
    abandoned, not joined: the thread can't keep the process alive."""
    import queue
    import threading

    out: queue.Queue = queue.Queue(maxsize=1)

    def run() -> None:
        try:
            out.put((True, fn()))
        except BaseException as e:  # noqa: BLE001  re-raised in the caller
            out.put((False, e))

    threading.Thread(target=run, name=f"deadline: {what}", daemon=True).start()
    try:
        ok, value = out.get(timeout=seconds)
    except queue.Empty:
        raise guard.GuardError(f"{what} did not answer within {seconds:g} s") from None
    if not ok:
        raise value
    return value

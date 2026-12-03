# Orchestrator helpers

Small tools the factory orchestrator uses to check renders before queueing a PR
(docs/FACTORY.md, docs/STATUS.md "Merge rule"). Both read the `ci-screenshots`
branch, so run `git fetch origin ci-screenshots` first. Both need Pillow and numpy.

- `render_diff.py <repo> <runA> <runB> [--allow-incomplete]`: per-scene mean abs / max / share of
  pixels over 2, as a Markdown table. Example:
  `python3 scripts/orchestrator/render_diff.py . runs/master/<sha> runs/pr-<n>/<sha>`.
- `compare_sheet.py <repo> <out.png> <runs> <labels> <scenes>`: a side-by-side
  sheet of the listed scenes, for showing the owner a before/after.
- `watchdog.py <state.json> [--interval 150] [--max-minutes 110]`: run in the
  background from the orchestrator session. Polls open PRs' checks and
  mergeability, the merge queue, master and new issues, and exits with a list of
  events (a failed or cancelled check, a PR all green, a new conflict, a merge,
  a queue change, a new issue) so the session wakes and acts. Re-arm it after
  handling the events; the state file makes it report only new changes.

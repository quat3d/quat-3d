# Orchestrator helpers

Small tools the factory orchestrator uses to check renders before queueing a PR
(docs/FACTORY.md, docs/STATUS.md "Merge rule"). Both read the `ci-screenshots`
branch, so run `git fetch origin ci-screenshots` first. Both need Pillow and numpy.

- `render_diff.py <repo> <runA> <runB>`: per-scene mean abs / max / share of
  pixels over 2, as a Markdown table. Example:
  `python3 scripts/orchestrator/render_diff.py . runs/master/<sha> runs/pr-<n>/<sha>`.
- `compare_sheet.py <repo> <out.png> <runs> <labels> <scenes>`: a side-by-side
  sheet of the listed scenes, for showing the owner a before/after.

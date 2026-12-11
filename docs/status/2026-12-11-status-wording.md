# CLAUDE.md: status lines for the per-PR entry files (2026-12-11, in review)

Only `CLAUDE.md`'s status lines change, as the maintainer answered:
- the lines that said to keep or update `docs/status.md` now say to add the PR's own entry as `docs/status/<YYYY-MM-DD>-<short-branch>.md`, with `docs/status.md` carrying only the pointer to that folder;
- the lines that said to read this project's status, or the dependencies', now say `docs/status.md` plus the newest `docs/status/` entries.

This change was meant for #66, but #66 merged before its commit was pushed. Docs only, so no Dell run was needed.

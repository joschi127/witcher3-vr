---
name: autonomous-session
description: >-
  Workflow for running an autonomous multi-step work session in this repository:
  collect approvals and open decisions upfront in one bundled dialog, execute
  independently using documented assumptions, stop only on critical blockers,
  and report results plus assumptions and follow-up questions at the end.
---

# Autonomous Session

Use this workflow when the maintainer asks for an autonomous work session (for
example when away from the PC or headset).

## Phase 1: Technical pre-check and bundled upfront alignment

Before opening the alignment dialog or making changes, run a quick read-only
**technical pre-check**:

- Inspect the relevant source code, existing infrastructure, build/test setup,
  and constraints (e.g. `local/NOTES.md`, existing hooks/addresses/scripts).
- Verify technical feasibility, identify concrete implementation paths and
  trade-offs, and surface any real blockers or ambiguities so the dialog is
  grounded in facts rather than guesses.

Then gather all open decisions and approvals in **one** concise `ask_question`
dialog:

1. **Scope & deliverables:** concrete work items and priorities.
2. **Pre-approved side effects:** explicitly confirm which actions are allowed
   without asking again during the session (e.g. local builds, `ctest`, headless
   smoke tests with backup/restore, local `git commit`, `git push` or releases).
3. **Post-session state:** whether game folders, `witcher3vr.ini`, and
   `Documents\The Witcher 3` should be restored to the saved play state or left
   in a specific test state.

Do not ask trivial yes/no questions separately if they can be folded into the
upfront dialog.

## Phase 2: Autonomous execution

Once the upfront dialog is answered:

1. Track progress with `update_steps` and execute end-to-end without stopping
   for minor decisions.
2. **Non-critical ambiguities:** choose the simplest, safest, repo-consistent
   default, record the assumption, and continue.
3. **Stop and ask ONLY on critical points:**
   - Unapproved destructive or external side effects (deletes, unapproved
     pushes, modifying unbacked-up saves or game installations).
   - Hard blockers (missing credentials, unresolvable build/test failures,
     unexpected regressions that cannot be safely fixed).
   - High-impact, hard-to-reverse architectural changes outside the agreed scope.
4. **Always respect repository rules** (`AGENTS.md`, `docs/guidelines.md`):
   - Back up before touching game directories or `Documents\The Witcher 3`, and
     leave them in the agreed end state.
   - Never commit logs, local paths, game files, reverse-engineering artifacts,
     or exact hardware identification.
   - Never include AI attribution in commit messages or PR descriptions.

## Phase 3: Final summary, assumptions, and follow-up questions

When the session finishes (or hits a critical stop), provide a concise summary
in the user's language containing:

1. **What was completed** (commits, files, build/test/headless verification).
2. **Current state** (git status, game directories, `Documents\The Witcher 3`).
3. **Assumptions made** during autonomous execution so the maintainer can review
   or override any of them.
4. **Follow-up questions** (only non-blocking items deferred until after
   completion).

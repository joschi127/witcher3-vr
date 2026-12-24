---
name: release
description: >-
  End-to-end checklist for building, verifying, packaging, and publishing a
  witcher3-vr fork release (own Semantic Versioning, e.g. v1.0.1) following
  docs/guidelines.md.
---

# Fork Release Workflow

Follow this procedure when the maintainer asks to cut a new fork release
(naming: Semantic Versioning since `v1.0.0`, see `docs/adr/0006-own-version-numbers.md`). Combine
with `autonomous-session` to collect upfront approval for game-directory
install tests, `git push`, tagging, and `gh release create`.

## 1. Pre-flight & hygiene checks

1. Verify branch is `remaster` and `git status` is clean.
2. Check outgoing commits (`git log origin/remaster..HEAD`) for data hygiene
   (`docs/guidelines.md`):
   - No game files, settings files, logs, reverse-engineering artifacts, local
     paths, credentials/tokens, or exact hardware identification.
   - No AI attribution in commit messages or release notes.
   - Code, docs, comments, commit messages, and filenames are in English.
3. Build the Release preset and run the full test suite (`ctest`), ensuring
   `Documents\The Witcher 3\dx12user.settings` is preserved/restored (e.g. via
   `local/build-logs/run-build.ps1 -SkipDeps`).
4. Run `w3vr_address_check.exe` against all cached Remaster executables
   (`5.01`, `5.01c`, `5.02`) and confirm `0 failed`.

## 2. Release notes

1. Draft `docs/releases/<version>.md` starting from
   `docs/releases/unreleased.md` (user-facing changes, excluded third-party
   parts, known issues), then append `docs/releases/quick-start.md` (without its
   leading comment) so every release shows the step-by-step quick start. When
   the install steps change, update it together with the README section
   "Quick start (step by step)".
2. Reset `docs/releases/unreleased.md` for the next cycle if its entries were
   promoted, and commit the release notes on `remaster`.

## 3. Package and inspect the ZIP

1. Run:
   ```powershell
   .\scripts\package-fork-release.ps1 -Version <version> -ReleaseNotes docs/releases/<version>.md
   ```
2. Verify the generated ZIP in `tmp/releases/`:
   - No `PDAFWPlugin.dll` and no `dlc/` (not redistributed; see
     `THIRD_PARTY_NOTICES.md`).
   - No local logs, `witcher3vr.ini`, or `dx12user.settings`.
   - `Witcher3VR/BUILD.txt` matches the SHA-256 of the newly built `dxgi.dll`
     and `Witcher3VRLauncher.exe`.

## 4. Install test from the ZIP (requires maintainer approval)

1. Confirm `local/play/play-501.ps1 -Action check` reports
   `RESULT: matches saved play state` (or note any deliberate staged test state)
   and back up the target game folder(s) under `local/game-backups/`.
2. Install from the release ZIP into 5.x (and 4.04 if 4.04 code changed) and
   run a headless OpenXR smoke test (`scripts/smoke-test.ps1` with
   `openxr-null-runtime` or SteamVR null driver), confirming gameplay reached
   and dual render active.
3. Restore the game folder(s) and `Documents\The Witcher 3` to the agreed
   post-test state and verify `play-501.ps1 -Action check` if restoring the play
   state.

## 5. Publish (requires maintainer approval)

1. Push `remaster` (`git push origin remaster`).
2. Tag the release commit (`git tag -a <version> <commit> -m "<version>"` and
   `git push origin <version>`).
3. Create the GitHub release (regular release unless the maintainer requests a
   pre-release):
   ```powershell
   gh release create <version> tmp/releases/<zip> tmp/releases/<sha256> `
     --repo joschi127/witcher3-vr --title "<version>" --notes-file docs/releases/<version>.md
   ```
4. Report the release URL, commit hash, SHA-256, and verification summary.

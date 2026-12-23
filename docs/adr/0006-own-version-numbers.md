# 0006: Own version numbers from v1.0.0

- Status: Accepted
- Date: 2026-12-24
- Decided by: the maintainer

## Context

Releases of this fork were named `v<original version>-remastered.<n>` (for example
`v0.9.8v2-remastered.10`), so every release pointed to the original v0.9.8v2 by tig3rmast3r it was
built on. By the end of 2026 the fork had diverged far from that release: support for 5.01, 5.01c
and 5.02, first person on 5.x, a reworked launcher and many fixes. The original author has said he
stays with Next-Gen 4.04, has no plans for a 5.x version and is fine with the fork being published
on its own (including on Nexus Mods). The old names were long, suggested a patch level of the
original release, and do not fit version fields such as the one on Nexus Mods.

## Decision

From the release after `v0.9.8v2-remastered.10` the fork uses its own version numbers, starting
with `v1.0.0`, and Semantic Versioning after that: `v1.0.x` for fixes, `v1.x.0` for new features
or supported game patches, a new major version for breaking changes (for example dropping a
supported game version or an incompatible INI change). Release notes still name the original
release the package is built on (third-party runtime files and game scripts come from it).

## Consequences

- Release names are short and fit Nexus Mods and other listings.
- The relation to the original mod is no longer visible in the version number; the release notes
  and the README credit the original release and its author instead.
- `scripts/package-fork-release.ps1` takes the version as free text, so nothing changes there; the
  naming rule in `docs/guidelines.md` and the release skill change.
- Old `v0.9.8v2-remastered.<n>` tags and release notes stay as they are.

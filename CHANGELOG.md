# Changelog

## 2026.12.21-Mortoize-RC4 — 2026-12-21

- Adapt active creature/gameobject indexes to complete spawn alternatives, revision checks and replacement builds.
- Resolve actual service/gather actors before interaction and expire copied RPG targets after source changes.
- Keep bulk bot bootstrap exclusive to closed-realm startup; queue in-game configuration reload through the existing world processor.
- Acknowledge new bootstrap characters and their Auth counts through the shared coordinator before continuing; refuse startup on an unresolved result.
- Refuse bootstrap on an unavailable account count and retain the ten-character bound while filling a partial account.
- Use the copied used-item identity for the post-use cooldown lookup.

## 2026.12.21-Mortoize-RC2 — 2026-12-21

- Standardize the established Mortoize identity, current product overview and separate version history.
- Document independent maintenance, original authors and the unconditional upstream PR prohibition.
- Route complete companion build, tests and Docker publication through WotLK Deployment.
- Add factual repository checks and own support/security navigation; preserve code, data and licence history.
- RC: full integrated validation is recorded by the matching Deployment release; no new client acceptance or deployment is implied.

Earlier implementation and release history is preserved in [historical notes](docs/history/CHANGELOG.before-maintenance.md).

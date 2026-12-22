# Notes for working on ZAHNARZT

- Start with HANDOFF.md. List the open PRs first; if one covers the topic, build on its branch.
- Notes only under `## Unreleased` in CHANGES.md, never touch VERSION. Open the PR and stop: `automerge` does the rest.
  `hold` keeps a PR from merging, `test` builds Windows only (a version to listen to).
- `fx/` is the shared part of the D4WN COLLECTION and must be the same in all twenty repos; its master is KLEBSTOFF's.
  This plugin's own: `plugin/Plugin.cpp` (parameters, presets, DSP), `plugin/Display.cpp`, `plugin/Texts.h`, `tests/plugin_tests.cpp`.
- Tests: `cmake -S tests -B build-tests && cmake --build build-tests && build-tests/engine_tests`.
  The panel: `cmake -B build -DFX_SNAPSHOT=ON`, target `FxShot`, `xvfb-run FxShot out.png [scale] [program] [pro 0/1]`.
- Never change parameter ids or ranges after a release. No personal names in public texts.

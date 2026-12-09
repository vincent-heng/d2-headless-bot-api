# Contributing

Issues and pull requests are welcome. Please keep the [legal notice](README.md#legal-notice) in mind: never add game files, data extracted from them, or code copied from Redivivus or from the game.

## Build and test

See the README for the build. Before sending a change:

```sh
scripts/test.sh                        # unit tests (no engine, no game files)
scripts/build.sh                       # the engine-linked targets must build without warnings
tests/smoke.sh                         # end to end, with your own game files in D2_MPQ_DIR
shellcheck scripts/*.sh tests/*.sh     # ShellCheck 0.12.0, settings in .shellcheckrc
```

CI runs the first two and shellcheck (`.github/workflows/ci.yml`). The smoke test needs game files, so it only runs on your machine; say in the pull request that it passed.

## Code layout

| Path | Contents |
| :-- | :-- |
| `src/bot_api.h` | The public C header |
| `src/bot_api.cpp` | State reads and world changes; the only file that includes engine headers, compiled with the engine's own flags |
| `src/bot_actions.cpp`, `src/bot_item_kind.cpp`, `src/bot_levels.cpp` | Packet actions and pure helpers, plain C++17 |
| `examples/` | The example bot (`simple_bot.cpp`), its path planner (`pathing.cpp`) and its entry point |
| `recorder/` | The replay recorder (`recorder.cpp`), the replay writer (`replay.cpp`), the replay checker (`check_replay.py`) |
| `viewer/` | The replay viewer, one offline HTML file |
| `replays/` | The replay bank (the three classes and the loot and runs demos), made by `scripts/record_bank.sh` |
| `tests/` | Unit tests (`unit_tests.cpp`, `test_check_replay.py`) and the smoke test |

Code that needs no engine goes into files without engine headers, so that it can be unit tested. New C and C++ code follows `.clang-format`.

## Engine facts must be cited

Every engine field, constant or packet layout used by the API is cited in [`docs/API_NOTES.md`](docs/API_NOTES.md) with its path and line in the Redivivus `Source` folder at the pinned commit, and a status:

- **Verified**: exercised by the example bot or a test here, with the observed value.
- **Seen**: seen working elsewhere, not reproducible from this repository.
- **Layout read**: read in the source, not exercised.
- **Guess**: anything else. Say so in the header comment too.

Do not upgrade a status without a run that shows it. If you move the Redivivus pin, re-check every cited line.

## Commits

Write commit messages and all committed text in English. One topic per commit; describe what changed and why.

# Third-party notices

The code in this repository is MIT licensed (see `LICENSE`). It builds against, but does not contain, the components below.

| Component | License | How it is used |
| :-- | :-- | :-- |
| [Redivivus](https://github.com/jaenster/redivivus), pinned commit `950fbe79b8ee` (git submodule, not copied) | MIT, "Copyright (c) 2026 the Redivivus contributors" | Headless Diablo II 1.14d server library. The bot API reads its engine structs and the example bot hosts its server. |
| [@dschu012/d2s](https://github.com/dschu012/d2s) 2.0.36 | ISC | Used once by the maintainer to generate the level 1 characters in `saves/`; not part of the build and not shipped. |

## Redivivus and Blizzard's code

Redivivus describes itself as the shipped Diablo II `Game.exe` recovered as C++ source, that is, a decompilation of Blizzard's program. The MIT license of Redivivus is a grant from its authors and cannot grant any right in Blizzard's underlying code. Therefore:

- This repository references Redivivus only as a submodule and contains none of its source.
- Programs built from this repository link that decompilation. **Do not distribute built binaries.**
- Use this project for offline research, on a private server running on your own machine. **Never use it on Battle.net**, or on any server or service whose terms forbid automation.
- If the upstream Redivivus repository disappears, the pinned commit can no longer be fetched by `git submodule update`. Any copy of that commit still works through `REDIVIVUS_SRC` (see the README).

## Game files and trademarks

This project contains no game files, no data extracted from them and no Blizzard assets. You must provide your own legitimate Diablo II and Lord of Destruction 1.14d files. Monster and level names shown in replays are read from your own files at run time and are not stored in this repository.

Diablo II and Lord of Destruction are trademarks of Blizzard Entertainment. This project is not affiliated with or endorsed by Blizzard. Nothing here is legal advice.

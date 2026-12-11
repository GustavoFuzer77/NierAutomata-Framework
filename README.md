# NierFramework

## Mod page
https://www.nexusmods.com/nierautomata/mods/858

Modding framework for **NieR:Automata** (Steam, x64, DX11), inspired by
[REFramework](https://github.com/praydog/REFramework). It loads as a proxy `dinput8.dll` and exposes
the game to mods through Lua scripts (`nierframework/autorun/*.lua`) and a C API for native plugins.

What mods can do today (full reference: [docs/lua-api.html](docs/lua-api.html)):

- **Player:** stats, HP / money / weapons / Pod programs, god mode, costumes, 2B / 9S swap, flight unit, virtual
  buttons and input blocking.
- **Entities:** list / spawn, HP, position, invincibility, damage events, meshes, animations (read / play),
  actions, bones, model swap.
- **Camera:** offset (distance, shoulder, height, pitch, yaw) and focus on any world point.
- **Pod, inventory, game texts, location, game state / speed / flags** and the game's own script functions.
- **Native plugins** through a stable C API (`include/nierframework/API.h`), plus an ImGui menu (**Insert**).
- **Bigger memory pools** for large texture / model mods (`[Memory] LimitBreak=1` in `nierframework/config.ini`):
  what Wolf's Limit Break does with a patched exe, done in memory at startup, so it survives game updates.

Every game address is found at runtime (no hardcoded offsets), and features whose address is missing turn
themselves off instead of crashing.

## Build

```
git clone --recursive <repo>
cd NierFramework
build_vs2022.bat
```

Requires Visual Studio 2022 and CMake >= 3.28. See [CLAUDE.md](CLAUDE.md) for the architecture and options.

Tests (no game launch needed): `powershell -ExecutionPolicy Bypass -File tools\run_all_tests.ps1`

## Install

Copy `build/src/<Config>/dinput8.dll` and `data/nierframework/` into the folder that contains
`NieRAutomata.exe`. Press **Insert** in-game to open the menu.

## Credits

Built on top of the research in [AutomataMP](https://github.com/praydog/AutomataMP) by praydog,
[kananlib](https://github.com/cursey/kananlib) and [safetyhook](https://github.com/cursey/safetyhook)
by cursey. See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## License

Copyright (C) 2026 Gustavo Fuzer.

NierFramework is free software: you can redistribute it and/or modify it under the terms of the
[GNU General Public License v3.0](LICENSE).
Forks and redistributed builds must keep this notice, ship their source under the same license
and state what they changed. Native plugins built against the API (`include/nierframework/API.h`)
run inside the framework and are covered by the same license. Third-party code keeps its own license, see
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

"NierFramework" is the name of the official project. Modified versions must not be presented
as the official release; please use a different name for a fork.

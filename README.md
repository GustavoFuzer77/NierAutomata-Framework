# NierFramework

## Mod page
https://www.nexusmods.com/nierautomata/mods/858

Modding framework for **NieR:Automata** (Steam, x64, DX11), inspired by
[REFramework](https://github.com/praydog/REFramework). It loads as a proxy `dinput8.dll` and exposes
the game to mods through Lua scripts (`nierframework/autorun/*.lua`) and a C API for native plugins.

> Status: early development. Working: proxy loader, ImGui menu (Insert), runtime anchors, entity explorer
> with RTTI classes, Lua scripting (`nierframework/autorun`), native plugins (`nierframework/plugins`, C API in
> `include/nierframework/API.h`), input blocking while the menu is open.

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

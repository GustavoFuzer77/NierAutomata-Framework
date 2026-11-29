# NierFramework

Modding framework for **NieR:Automata** (Steam, x64, DX11), inspired by
[REFramework](https://github.com/praydog/REFramework). It loads as a proxy `dinput8.dll` and exposes
the game to mods through Lua scripts (`nierframework/autorun/*.lua`) and a C API for native plugins.

> Status: early development (phase 1/2).

## Build

```
git clone --recursive <repo>
cd NierFramework
build_vs2022.bat
```

Requires Visual Studio 2022 and CMake >= 3.28. See [CLAUDE.md](CLAUDE.md) for the architecture and options.

## Install

Copy `build/src/<Config>/dinput8.dll` and `data/nierframework/` into the folder that contains
`NieRAutomata.exe`. Press **Insert** in-game to open the menu.

## Credits

Built on top of the research in [AutomataMP](https://github.com/praydog/AutomataMP) by praydog,
[kananlib](https://github.com/cursey/kananlib) and [safetyhook](https://github.com/cursey/safetyhook)
by cursey. See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

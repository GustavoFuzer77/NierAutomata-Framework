# Third-party notices

NierFramework uses or derives code from the following projects. Full license texts live
in each project's folder under `third_party/` (or in the fetched source under `build/_deps/`).

| Project | License | Copyright | Usage |
|---|---|---|---|
| [AutomataMP](https://github.com/praydog/AutomataMP) | MIT | (c) 2022 praydog | SDK structures and hook points ported into `src/sdk/` (each ported file carries the MIT notice) |
| [kananlib](https://github.com/cursey/kananlib) | BSL-1.0 | cursey | Scanning, RTTI, disassembly, emulation (submodule) |
| [safetyhook](https://github.com/cursey/safetyhook) | BSL-1.0 | cursey | Inline / mid hooks (submodule) |
| [Dear ImGui](https://github.com/ocornut/imgui) | MIT | (c) 2014-2026 Omar Cornut | UI (submodule) |
| [Lua](https://github.com/lua/lua) | MIT | (c) 1994-2026 Lua.org, PUC-Rio | Scripting runtime (submodule) |
| [sol2](https://github.com/ThePhD/sol2) | MIT | (c) 2013-2022 Rapptz, ThePhD, and contributors | Lua bindings (submodule) |
| [spdlog](https://github.com/gabime/spdlog) | MIT | (c) 2016-present Gabi Melman and contributors | Logging (submodule) |
| [bddisasm](https://github.com/bitdefender/bddisasm) | Apache-2.0 | Bitdefender | Disassembler/emulator used by kananlib (fetched) |
| [Zydis](https://github.com/zyantific/zydis) | MIT | (c) 2014-2024 Florian Bernd | Disassembler used by safetyhook (fetched) |

## AutomataMP license (MIT)

```
MIT License

Copyright (c) 2022 praydog

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

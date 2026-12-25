# TGF - TASIMAS GUI Framework

Phase 0: core foundation (memory, containers, logging, UTF-8, math) plus a Win32 window cleared by Direct3D 11 and by a CPU rasterizer. Minimum OS: Windows 10 x64. Phase 1 adds the Windows platform layer: input, window kinds, idle-friendly event loop, clipboard, drop and file dialogs (run `tgf_showcase` to try them).

## Build (Windows, Visual Studio 2022)

```
cmake --preset windows
cmake --build build/windows --config Release
build\windows\bin\Release\tgf_showcase.exe
```

The default build is `tgf.dll` (with its import `tgf.lib`). Use `--preset windows-static` for a static library.

## Test and benchmark

```
ctest --test-dir build/windows -C Release --output-on-failure
build\windows\bin\Release\tgf_bench.exe --weak
```

CI builds on Linux and Windows. After each push to `main`, the dashboard is written to `DASHBOARD.md` on the `bench-data` branch.

See [docs/WEAK_MACHINE.md](docs/WEAK_MACHINE.md) for testing without spare hardware.

Copyright (c) 2026 TASIMAS. All rights reserved. License to be decided before the first public release.

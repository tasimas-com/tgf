# TGF - TASIMAS GUI Framework

Core foundation (memory, containers, logging, UTF-8, math) and a platform layer for Windows 10+ x64 and macOS 11+: windows (Direct3D 11 or Metal, with a CPU rasterizer as backup), input, IME, idle-friendly event loop, clipboard, drop and file dialogs. Linux windows are not written yet. Run `tgf_showcase` to try it.

## Check that it works (any platform)

```
tgf_doctor                      # prints every check: OK, WARN, FAIL or SKIP
tgf_doctor --report report.txt  # also saves the output
tgf_doctor --show-dialog        # shows a sample error dialog
```

`tgf_doctor` also writes `tgf_doctor.log`.

## Errors and warnings

TGF first tries to repair a problem silently (retry, safe defaults, CPU drawing, temporary folder). It reports only when something went wrong or may go wrong, with a cause, a possible solution and a code such as `TGF-GFX-001` (see `src/core/errors.cpp`). Reports go to the console, the log file (`tgf::log::open_file`) and a TGF dialog. `TGF_NO_DIALOGS=1` turns dialogs off.

## Build (macOS, Linux)

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
./build/bin/tgf_doctor
```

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

CI builds on Linux, Windows and macOS. After each push to `main`, the dashboard is written to `DASHBOARD.md` on the `bench-data` branch.

See [docs/WEAK_MACHINE.md](docs/WEAK_MACHINE.md) for testing without spare hardware.

Copyright (c) 2026 TASIMAS. All rights reserved. License to be decided before the first public release.

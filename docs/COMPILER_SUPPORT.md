# TGF compiler and source-quality policy

**Policy re-audited: 2026-12-07**

TGF uses C++20 (`CMAKE_CXX_STANDARD=20`) with language extensions disabled. A compiler
generation is not considered verified merely because it appears in a policy table: its CI
job must build the library, showcase, and tests with warnings treated as errors.

| Compiler family | Required current pair | Checked-in CI pair | Status |
|---|---:|---:|---|
| Microsoft MSVC Build Tools | 14.52 / 14.51 | 14.52 / 14.51 | CI #591 passed Debug/Release for both generations; exact toolsets verified |
| LLVM Clang | 23.x / 22.x | 23.x / 22.x | CI #591 passed Debug/Release; Source Quality #517 passed both LLVM lanes |
| GNU GCC | 16.x / 15.x | 16.x / 15.x | CI #591 passed Debug/Release for both generations |

Microsoft announced MSVC Build Tools 14.52 as generally available on 2026-11-16 and
designated it an LTS release. It is available with Visual Studio 2026 18.12 on the Stable
channel and Visual Studio 2026 LTSC 18.11. The GitHub `windows-2025` runner uses the
18.12.0 Stable channel; the helper explicitly selects that same instance before servicing.
MSVC 14.51 remains the preceding Standard-support
generation. TGF's stable Tier-1 release gate therefore uses 14.52/14.51. The Windows CI jobs select the runner's Visual Studio 18.12 instance using the `vswhere` instance ID,
then service the Stable feed using Microsoft's `VisualStudio.18.Stable` channel ID. They request the
latest x64/x86 toolset for 14.52 and the explicit 14.51 component, then verify the actual `cl.exe`
version and `VCToolsVersion` before building.

References: Microsoft's [14.52 general-availability and LTS announcement (16 November 2026)](https://devblogs.microsoft.com/cppblog/msvc-build-tools-version-14-52-now-generally-available/),
[Visual Studio 2026 LTSC 18.11 announcement](https://devblogs.microsoft.com/visualstudio/announcing-visual-studio-2026-ltsc-1811/),
and [Visual Studio 2026 release history](https://learn.microsoft.com/en-us/visualstudio/releases/2026/release-history).

## Current hosted verification (2026-12-07)

The current `main` code commit `f225391f0b26d0462d9ce76a272ed7b1b7c08b04` passed [TGF CI run #591](https://github.com/tasimas-com/tgf/actions/runs/47690376369): **14/14 jobs** across GCC 15/16, LLVM Clang 22/23, MSVC 14.52/14.51, and AppleClang in Debug and Release. All 14 builds and CTest steps passed with `TGF_WARNINGS_AS_ERRORS=ON`, and all 14 per-job CTest log artifacts were uploaded. MSVC 14.52 used toolset 14.52.37025 / `cl.exe` 19.52.37029.0; MSVC 14.51 used toolset 14.51.36231 / `cl.exe` 19.51.36263.0. Both 14.51 configurations passed all 18 CTest cases.

[Source Quality run #517](https://github.com/tasimas-com/tgf/actions/runs/47690376341) passed both LLVM lanes. Each checked 29 C/C++ files with clang-format, completed a full TGF clang-tidy build with warnings-as-errors, built the matching IWYU release, and passed the strict IWYU build. Hosted package versions were LLVM/Clang 22.1.8 + IWYU 0.26 and the apt.llvm.org LLVM/Clang 23.1.8 snapshot + IWYU 0.27. The official LLVM release index lists 23.1.7 and 22.1.8 as the latest release tags on this review date; the 23.1.8 apt package is reported separately as the hosted snapshot.

[SBOM run #192](https://github.com/tasimas-com/tgf/actions/runs/47690376404) and [Build Performance run #197](https://github.com/tasimas-com/tgf/actions/runs/47690376442) also passed on the same code commit. Runs #568, #579, and #580 are historical/incomplete and are superseded by run #591.

## Historical hosted Tier-1 verification (2026-10-17)

The latest complete matrix passed in GitHub Actions [run #193](https://github.com/tasimas-com/tgf/actions/runs/39056856383)
on commit `f9674c393c8ff09ed46625b4b4334350b413b6c2`: **14/14 jobs** across Debug and Release. An earlier baseline is retained in the project history.

| Compiler | Exact version reported | Toolset | Debug | Release |
|---|---|---|---:|---:|
| MSVC | 19.51.36260.0 | 14.51.36231 | Pass | Pass |
| MSVC | 19.50.35739.0 | 14.50.35717 | Pass | Pass |
| LLVM Clang | 23.1.4 | — | Pass | Pass |
| LLVM Clang | 22.1.2 | — | Pass | Pass |
| GNU GCC | 16.0.1 | — | Pass | Pass |
| GNU GCC | 15.2.0 | — | Pass | Pass |

The native macOS compatibility lane also passed Debug and Release with AppleClang
17.0.0. Every matrix build used `TGF_WARNINGS_AS_ERRORS=ON`. The workflow verifies
the GCC/Clang major version before CMake configuration; on Windows it checks both
the `cl /Bv` compiler version and the actual `VCToolsVersion`, then configures the
matching MSVC/Ninja preset.

All 14 CTest artifacts from run #193 were downloaded and inspected. Every ZIP is valid, every
`LastTest.log` contains **11/11 passing CTest entries**, and every showcase reports
26 checks with zero failures (**154/154 CTest test executions passed**).

## Historical hosted status (2026-11-17)

On the current `main` commit `7e9dad1581be59e1df6adf9caa7572a1129d518e`,
[TGF CI run #412](https://github.com/tasimas-com/tgf/actions/runs/44089512975) passed
all 14 configured jobs across GCC 15/16, Clang 22/23, MSVC 14.50/14.51, and AppleClang
17 in Debug and Release. [Source Quality run #338](https://github.com/tasimas-com/tgf/actions/runs/44089512797)
passed both LLVM lanes. These results confirm the checked-in matrix, but the MSVC pair is
now stale because 14.52 reached general availability on 2026-11-16. That run is historical evidence for the previous compiler pair; the new 14.52/14.51 policy is
not verified until the refreshed matrix passes.

## Local developer environment

The available local Linux environment has GCC 14.2 and Clang 17. Those are useful
additional backward-compatibility checks, but they are older than the supported
Tier-1 targets. No native MSVC environment is available locally; the MSVC evidence
above comes from the native Windows GitHub-hosted runner, not from a local
cross-compiler.

## Historical hosted source-quality verification (2026-10-17)

GitHub Actions [run #119](https://github.com/tasimas-com/tgf/actions/runs/39056856378)
passed both source-quality jobs on commit `f9674c393c8ff09ed46625b4b4334350b413b6c2`.

| Tool | LLVM 22 lane | LLVM 23 lane |
|---|---|---|
| clang-format | 22.1.8 — pass | 23.1.4 — pass |
| clang-tidy | 22.1.8 — full TGF build passed | 23.1.4 — full TGF build passed |
| Include-What-You-Use | 0.26 — strict full build passed | 0.27 — strict full build passed |

The formatter checked all 29 repository-owned C/C++ source files. Both static
analysis builds used `TGF_WARNINGS_AS_ERRORS=ON`. The IWYU lane uses
`-Xiwyu;--error`, verifies the exact IWYU release, and checks implementation and
showcase translation units. Only the generated public-header self-containment
harness is excluded: it intentionally includes each header twice without using
symbols, so IWYU would otherwise ask to delete the includes being tested. The
normal compiler/CTest matrix still compiles that harness in every configuration.


## Warnings are errors

`TGF_WARNINGS_AS_ERRORS` defaults to `ON`.

- MSVC: `/W4` and `/WX`; C4324 is narrowly disabled because cache-line padding
  from intentional `alignas` is expected in the concurrency primitives.
- GCC/Clang: `-Wall -Wextra -Wpedantic -Wshadow -Wconversion
  -Wsign-conversion -Wnon-virtual-dtor -Wold-style-cast -Wcast-align
  -Wformat=2` and `-Werror`.
- Core implementation targets also disable exceptions and RTTI according to
  ADR-0001. Public-header compatibility checks deliberately retain them.

Developers may turn warnings-as-errors off temporarily for local investigation,
but CI and release validation must leave it enabled. Suppressions must be narrow,
commented, and compiler-specific where possible.

## Formatting

`.clang-format` is the single source of formatting rules. The supported formatter
major versions are 22 and 23. When `clang-format` is installed, CMake provides:

```sh
cmake --build build/release --target format-check
cmake --build build/release --target format-fix
```

The equivalent direct check is:

```sh
python tools/check_format.py --clang-format clang-format
```

Do not reformat generated files, build output, or third-party code.

## Static analysis

`.clang-tidy` enables focused `bugprone`, `clang-analyzer`, `performance`, and
`portability` checks. Enable it at configure time:

```sh
cmake -S . -B build/tidy -G Ninja \
  -DTGF_ENABLE_CLANG_TIDY=ON -DTGF_WARNINGS_AS_ERRORS=ON
cmake --build build/tidy
```

Include-What-You-Use can be enabled independently:

```sh
cmake -S . -B build/iwyu -G Ninja \
  -DTGF_ENABLE_IWYU=ON -DTGF_WARNINGS_AS_ERRORS=ON
cmake --build build/iwyu
```

Use IWYU 0.27 with LLVM/Clang 23 or IWYU 0.26 with LLVM/Clang 22. The tools are
opt-in for ordinary local builds, but must be run in the quality-analysis jobs
when those jobs are available. Tool absence is never reported as a successful
analysis run.

## Official version references

- [Microsoft MSVC compiler versions](https://learn.microsoft.com/en-us/cpp/overview/compiler-versions)
- [What's new for MSVC Build Tools](https://learn.microsoft.com/en-us/cpp/overview/what-s-new-for-msvc)
- [GCC release timeline](https://gcc.gnu.org/releases.html)
- [LLVM releases](https://releases.llvm.org/)
- [Clang release notes](https://releases.llvm.org/23.1.0/tools/clang/docs/ReleaseNotes.html)
- [clang-format documentation](https://clang.llvm.org/docs/ClangFormat.html)
- [Include-What-You-Use releases and compatibility](https://include-what-you-use.org/)

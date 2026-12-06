**Latest hosted evidence (2026-12-06):** On documentation commit `64b0dd9976399c426e9e5e6bc8edc0c06cc2dd16`, [TGF CI run #580](https://github.com/tasimas-com/tgf/actions/runs/47685000766) has 12/14 jobs completed successfully; both MSVC 14.51 Debug/Release jobs remain in progress. [Source Quality run #506](https://github.com/tasimas-com/tgf/actions/runs/47685000789) is still running both LLVM lanes. [Build Performance run #186](https://github.com/tasimas-com/tgf/actions/runs/47685000812) and [SBOM run #181](https://github.com/tasimas-com/tgf/actions/runs/47685000895) passed. Earlier runs #568 and #579 were cancelled by later documentation commits. Do not mark the compiler/source-quality gate complete until all pending jobs succeed.

TGF uses five principal GitHub Actions workflows:

- [`.github/workflows/ci.yml`](../.github/workflows/ci.yml) builds and runs CTest on pushes,
  pull requests, and manual dispatches.
- [`.github/workflows/source-quality.yml`](../.github/workflows/source-quality.yml) runs the required source-quality checks with LLVM/Clang 22 and 23: clang-format, clang-tidy, and Include-What-You-Use.
- [`.github/workflows/nightly-benchmarks.yml`](../.github/workflows/nightly-benchmarks.yml)
  runs the core showcase benchmarks only on a dedicated Linux host after its CPU-frequency
  preflight passes.
- [`.github/workflows/build-performance.yml`](../.github/workflows/build-performance.yml)
  measures clean/incremental build times and per-public-header compilation cost.
- [`.github/workflows/sbom.yml`](../.github/workflows/sbom.yml)
  enforces the third-party registry and publishes an SPDX 2.3 dependency SBOM.

## Historical P0.1.4 verification — 13 November 2026

The final hosted compiler matrix [run #383](https://github.com/tasimas-com/tgf/actions/runs/43413133994) and all CTest artifacts are recorded in [the P0.1.4 evidence report](audit/2026-11-13/P0_1_4_CI_EVIDENCE.md). The matrix covers GCC 15/16, Clang 22/23, MSVC 14.50/14.51 and AppleClang 17, each in Debug and Release. All 14 jobs passed; all 14 ZIPs passed integrity checks and contain an 11-test passing log. The host preflight and inventory tests now explicitly reject container virtualization. Source-quality run [#309](https://github.com/tasimas-com/tgf/actions/runs/43413133983) passed both LLVM lanes; clang-format checked all 29 repository-owned C/C++ sources, with complete clang-tidy and strict IWYU builds.

**Benchmark-host boundary:** the owner-approved 2026-10-17 waiver for physical-host provisioning and runner registration remains active. No physical pinned-frequency runner or dedicated-host benchmark result is claimed. The nightly job must remain gated until the waiver is reversed and the runbook's real-host acceptance process is completed.

## Earlier hosted Tier-1 matrix baseline (run #30)

Run #30 completed successfully with **14/14 jobs**: seven compiler targets, each built and tested in Debug and Release. The compiler-version probes assert GCC/Clang major versions and both the MSVC compiler version and selected `VCToolsVersion`; no job may silently substitute another toolset. All configure steps explicitly set `TGF_WARNINGS_AS_ERRORS=ON`.

| Hosted runner | Compiler actually reported by the job | Debug | Release |
|---|---|---:|---:|
| `ubuntu-26.04` | GCC 16.0.1 | Pass | Pass |
| `ubuntu-26.04` | GCC 15.2.0 | Pass | Pass |
| `ubuntu-26.04` | Ubuntu LLVM Clang 23.1.4 | Pass | Pass |
| `ubuntu-26.04` | Ubuntu LLVM Clang 22.1.2 | Pass | Pass |
| `windows-2025` | MSVC 19.51.36260.0, toolset 14.51.36231 | Pass | Pass |
| `windows-2025` | MSVC 19.50.35739.0, toolset 14.50.35717 | Pass | Pass |
| `macos-15` | AppleClang 17.0.0 (Xcode compatibility lane) | Pass | Pass |

The MSVC 14.50 lane installs the exact Visual Studio component when absent, then checks
`cl /Bv` and `VCToolsVersion` before configuring. Its selected path was
`Microsoft Visual Studio/18/Enterprise/VC/Tools/MSVC/14.50.35717`; the 14.51 path was
`Microsoft Visual Studio/18/Enterprise/VC/Tools/MSVC/14.51.36231`.

Every job passed all seven CTest entries: `showcase_checks`, `dependency_dag`,
`dependency_dag_bindings_rule`, `cmake_preset_matrix`, `ci_workflow_contract`,
`benchmark_host_policy`, and `compiler_policy`. All 14 uploaded artifacts were downloaded
and inspected: each ZIP passed its integrity check and contained a `LastTest.log` with seven
passing tests. That is **98/98 successful CTest executions**. Every showcase log also reported
**26 checks, 0 failed**.

| Artifact | GitHub artifact ID |
|---|---:|
| `ctest-msvc-14.50-release-Windows` | 11980290689 |
| `ctest-msvc-14.51-release-Windows` | 11979055145 |
| `ctest-appleclang-debug-macOS` | 11978820974 |
| `ctest-gcc-15-release-Linux` | 11978656249 |
| `ctest-msvc-14.51-debug-Windows` | 11978606404 |
| `ctest-msvc-14.50-debug-Windows` | 11978577365 |
| `ctest-clang-23-release-Linux` | 11978356521 |
| `ctest-clang-22-debug-Linux` | 11978311464 |
| `ctest-clang-22-release-Linux` | 11978217757 |
| `ctest-gcc-16-release-Linux` | 11977538647 |
| `ctest-clang-23-debug-Linux` | 11977389139 |
| `ctest-appleclang-release-macOS` | 11977284004 |
| `ctest-gcc-15-debug-Linux` | 11977063741 |
| `ctest-gcc-16-debug-Linux` | 11976839382 |

Run #30: <https://github.com/tasimas-com/tgf/actions/runs/38745686719>
(commit `a4169289e8ea031b005aefba7a89d9e13a4075c2`). The run was triggered by the pull request
and validates the exact PR head.

## Historical initial hosted baseline (runs #13 and #14)

Runs #13 and #14 each completed successfully with **8/8 jobs**. Each compiler target ran Debug and Release.

| Hosted runner | Compiler actually reported by the job | Debug | Release |
|---|---|---:|---:|
| `ubuntu-26.04` | GCC 15.2.0 | Pass | Pass |
| `ubuntu-26.04` | Ubuntu LLVM Clang 22.1.2 | Pass | Pass |
| `windows-2025` | MSVC 19.51.36260.0, toolset 14.51.36231 | Pass | Pass |
| `macos-15` | AppleClang 17.0.0 (Xcode) | Pass | Pass |

The Windows runner log identifies the installed compiler path under
`Microsoft Visual Studio/18/Enterprise/VC/Tools/MSVC/14.51.36231`. The job is therefore
described as **MSVC 14.51 on the Windows hosted image**. It must not be described as Visual Studio
2022 merely because an earlier workflow label used that name.

Every one of the eight jobs passed all seven CTest entries:

1. `showcase_checks`
2. `dependency_dag`
3. `dependency_dag_bindings_rule`
4. `cmake_preset_matrix`
5. `ci_workflow_contract`
6. `benchmark_host_policy`
7. `compiler_policy`

That is **56 successful test executions per run, 112 across both accepted runs**. Each job uploaded a `LastTest.log` artifact. All eight
artifact ZIPs were downloaded, checked for ZIP integrity, and inspected; every log reported
`100% tests passed, 0 tests failed out of 7`.

| Artifact | GitHub artifact ID |
|---|---:|
| `ctest-gcc-15-debug-Linux` | 11969543684 |
| `ctest-clang-22-debug-Linux` | 11969513753 |
| `ctest-msvc-vs2022-debug-Windows` | 11969448906 |
| `ctest-appleclang-debug-macOS` | 11969353813 |
| `ctest-appleclang-release-macOS` | 11969328839 |
| `ctest-msvc-vs2022-release-Windows` | 11968944064 |
| `ctest-gcc-15-release-Linux` | 11968903986 |
| `ctest-clang-22-release-Linux` | 11968869037 |

Run #13: <https://github.com/tasimas-com/tgf/actions/runs/38730051352> (commit `c73987167e7bf761ba6fe9ca558cf85b9b0b5780`).  
Run #14: <https://github.com/tasimas-com/tgf/actions/runs/38738723466> (commit `8a2cfff31e4502ba142e444a01c0308a489dfac0`).

## Caching and artifacts

The current workflow uses `actions/cache@v6` to cache the CMake build directory per runner,
compiler, configuration, and relevant source/configuration hash. This is **incremental build
caching**, not an sccache compiler cache. The CTest log is uploaded per job with
`actions/upload-artifact@v7` and retained for 14 days.

The CI contract test checks the explicit seven-target/two-configuration matrix, exact compiler binaries/toolsets and version probes, Windows MSVC/Ninja configuration, cache path, artifact upload, and nightly runner guard.

## Module dependency enforcement (P0.1.6)

`tools/check_deps.py` enforces the dependency matrix in the root `TODO.md` §4. It rejects
undeclared TGF module edges, non-canonical cross-module includes, include-path traversal,
macro-based include directives that cannot be validated, unknown module names, and includes
that bypass another module's public header tree. `widgets` can depend only on `ui`;
`pro` can depend only on `widgets` and `ui`; `tools`, `host`, and `c` can consume any
architectural layer through public headers; and `bindings` can consume only the public C ABI.
RHI backend implementations are isolated from one another, and public headers cannot expose
the platform/graphics SDK and implementation-only third-party headers covered by the policy.
The checker also retains repository-layout and machine-specific absolute-path checks.

The checker parses the normative table and fails when its executable policy drifts from
`TODO.md`. Its black-box regression suite exercises all **38 allowed** and **94 forbidden**
directed module edges, along with relative-include bypasses, private/missing public headers,
SDK leaks, RHI cross-backend includes, uppercase/unknown module names, path traversal,
non-literal includes, policy drift, and path hygiene. It also verifies that ordinary string
and character literals containing `#include`, named-module imports, Objective-C imports,
and comment-looking text are not mistaken for dependency directives.

Symlink handling is fail-closed: source-file links are strictly resolved and may not escape
the repository or their owning module/consumer scan boundary; directory links are rejected
inside scanned source trees; and required top-level scan roots cannot be symlink aliases.
Regression fixtures include accepted same-module and same-consumer file links, plus rejected
file and directory escapes across repository/module/consumer boundaries and top-level
in-repository/out-of-repository aliases.

When `TGF_BUILD_TESTS=ON`, CMake requires Python 3.10+ instead of silently omitting policy
tests. CTest runs both `dependency_dag` (the real repository) and
`dependency_dag_policy_regressions` (the positive/negative fixture suite). Every hosted
compiler/OS matrix job explicitly installs Python 3.13 with `actions/setup-python@v7`
before configure/build/test, so the dependency gate cannot disappear on a runner missing
a system Python installation.

Hosted verification on commit `597887791105638b7b7202ace314bf1af0141596` passed
[TGF CI run #388](https://github.com/tasimas-com/tgf/actions/runs/43416718257) with 14/14
jobs and [Source Quality run #314](https://github.com/tasimas-com/tgf/actions/runs/43416718274)
with 2/2 jobs. All 14 CTest artifacts were inspected: 11/11 tests passed in each artifact
(154/154 executions, zero failures). The per-artifact evidence is in
[`P0_1_6_DEPENDENCY_DAG_EVIDENCE.md`](audit/2026-11-13/P0_1_6_DEPENDENCY_DAG_EVIDENCE.md).

## Source-quality enforcement (P0.1.3.c–e)

The dedicated source-quality workflow runs on pushes, pull requests, and manual dispatches for both supported LLVM generations. It installs version-matched clang-format and clang-tidy packages, checks every repository-owned C/C++ source file, and builds IWYU from its matching release tag (0.26 for LLVM 22; 0.27 for LLVM 23). It then builds TGF with `TGF_ENABLE_CLANG_TIDY=ON` and `TGF_ENABLE_IWYU=ON`, keeping warnings-as-errors enabled. These jobs are required CI checks: missing tools, unsupported versions, format drift, analyzer diagnostics, or IWYU include violations fail the workflow. The local CMake switches remain opt-in so ordinary developers are not forced to install LLVM analysis tools.

`source_quality_workflow` CTest protects the presence of this CI lane, its LLVM/IWYU compatibility pairs, and strict analyzer configuration. `format_checker_discovery` verifies that the formatter discovers source files in future module directories while excluding generated and vendored trees.

## Historical source-quality completion evidence (P0.1.3 quality tooling) — 17 November 2026

On the 17 November 2026 snapshot, LLVM 22/23 source-quality workflow [run #338](https://github.com/tasimas-com/tgf/actions/runs/44089512797) passed both jobs on that historical main commit. The workflow continues to enforce repository-wide formatting, complete TGF Debug clang-tidy builds with warnings-as-errors, and strict IWYU for implementation/showcase translation units. The generated duplicate-include public-header harness is intentionally excluded from IWYU only because its duplicate includes are the subject of that test.

This confirms the LLVM source-quality portion of P0.1.3. CI run #412 is historical evidence for the previous 14.50/14.51 matrix; the current release gate has moved to 14.52/14.51 and must pass the full hosted run. These checks do not provision a pinned-frequency benchmark host, produce Tier-A competitor benchmarks, close the remaining ADR/research-spike work, or satisfy the overall Phase 0 exit criteria. Earlier run #304, #309, #193, and #119 records are historical evidence.

## Second-run artifact evidence

Run #14 artifact IDs: `11975135189`, `11975130127`, `11974769084`, `11974489507`, `11973969685`, `11973939741`, `11973764489`, and `11973644936`. Each archive passed ZIP integrity checks and contained a LastTest.log with seven successful test entries.

## Dedicated nightly benchmark runner

See the step-by-step [dedicated benchmark runner setup guide](BENCHMARK_RUNNER_SETUP.md) before provisioning or enabling a host.


The nightly workflow now also runs tools/check_benchmark_host.py --require-bare-metal
to require x86-64 and positive no-VM evidence, then captures
benchmark-artifacts/host-inventory.json with tools/collect_benchmark_host_inventory.py.
The inventory contains CPU topology/microcode, memory, non-serial DMI/firmware fields, every
CPUFreq policy, thermal-zone/hwmon readings, OS/kernel and selected build-tool versions, and
allowlisted runner metadata. It is uploaded with the benchmark report. The collector is
read-only; host frequency changes remain an administrator-controlled provisioning step.

The nightly workflow remains intentionally gated under the active owner-approved scope waiver. Its latest scheduled execution [run #28](https://github.com/tasimas-com/tgf/actions/runs/43211725951) was skipped by the readiness gate. It requires a self-hosted Linux x64 runner with
all labels:

```text
self-hosted, linux, x64, tgf-benchmark-pinned
```

It also requires the repository Actions variable `TGF_BENCHMARK_RUNNER_READY=true`. That
variable must remain unset until a dedicated machine is provisioned and
`python3 tools/check_benchmark_host.py` passes. The machine must use the `performance` governor
and fixed minimum/maximum CPU frequency policies. No successful nightly benchmark run is claimed.

## Local workflow checks

These repository checks are registered in CTest when `TGF_BUILD_TESTS=ON`; CMake requires Python 3.10+ rather than silently omitting policy tests:

- `ci_workflow_contract`: verifies the workflow matrix, toolchain labels, Windows MSVC/Ninja
  steps, build cache, artifact upload, and benchmark safety gate.
- `benchmark_host_policy`: eleven controlled scenarios cover CPU-frequency policy validation and fail-closed x86-64/bare-metal detection, including explicit container rejection.
- `benchmark_host_inventory`: six controlled scenarios validate CPU/memory/OS/frequency/thermal/DMI collection, VM/container metadata, and runner-metadata allowlisting.
- `community_governance_policy`: verifies the contributor guide, Code of Conduct, GitHub issue/PR templates, ADR template/index, and their repository-specific contracts.

## Official references

- [GitHub-hosted runner labels and hardware](https://docs.github.com/en/actions/reference/runners/github-hosted-runners)
- [CMake compiler launcher generator support](https://cmake.org/cmake/help/latest/prop_tgt/LANG_COMPILER_LAUNCHER.html)
- [MSVC Developer Command Prompt action](https://github.com/ilammy/msvc-dev-cmd)
- [Checkout action](https://github.com/actions/checkout)
- [Upload artifact action](https://github.com/actions/upload-artifact)
- [GitHub Actions cache](https://github.com/actions/cache)
- [GitHub Actions self-hosted runners](https://docs.github.com/en/actions/concepts/runners/self-hosted-runners)


## Coding standard policy (P0.1.5)

The normative coding rules are in [CODING_STANDARD.md](CODING_STANDARD.md). They define
naming, includes, ownership/lifetime, error handling, thread-safety, real-time and memory
discipline, public API documentation, and the pre-1.0 / 1.x / planned C ABI stability levels.
The style values are sourced from `.clang-format`, while `.clang-tidy` points back to the
same normative document.

The `coding_standard_policy` CTest entry runs
`tools/check_coding_standard.py`. It protects the required policy sections and key
architectural commitments from accidental deletion or drift. It is a documentation-contract
check, not a substitute for code review, clang-format, clang-tidy, or ABI analysis.


## Contributor and governance policy (P0.1.7)

The repository's contributor workflow is documented in [`CONTRIBUTING.md`](../CONTRIBUTING.md).
The community behavior and reporting policy is [`CODE_OF_CONDUCT.md`](../CODE_OF_CONDUCT.md).
GitHub issue forms are in `.github/ISSUE_TEMPLATE/`; the pull-request checklist is
`.github/PULL_REQUEST_TEMPLATE.md`; and new decision records use
[`docs/adr/TEMPLATE.md`](adr/TEMPLATE.md), with ID and status rules in the ADR index.

The `community_governance_policy` CTest invokes `tools/check_community_files.py`. It
verifies that the policy files and required sections exist, the contributor guide reflects
TGF's actual build/test/licensing state, the Code of Conduct contains reporting and
anti-retaliation provisions, issue forms use known field types and unique IDs, the PR
template requests validation/compatibility/ADR evidence, the ADR template includes decision
metadata and lifecycle sections, and the README links contributor policies. It is a
repository contract check rather than a replacement for maintainer judgment or GitHub's
server-side form validation.

When PyYAML is installed, the checker also parses each issue form. The hosted workflow does
not install PyYAML, so that CTest lane uses the stdlib static-contract path. The committed
bug and feature forms were independently parsed with PyYAML 6.0.3 during the P0.1.7 audit.

**P0.1.7 hosted verification:** implementation commit
`852d724fae3e74f33b78e05ab20cc72de19e0f53` passed [TGF CI run #392]
(https://github.com/tasimas-com/tgf/actions/runs/43429879957) with 14/14 matrix jobs.
All 14 CTest artifacts passed ZIP integrity checks and contained 12/12 passing tests,
including `community_governance_policy` (168/168 CTest executions). [Source Quality run #318]
(https://github.com/tasimas-com/tgf/actions/runs/43429879999) passed both LLVM jobs. See
[`P0_1_7_COMMUNITY_GOVERNANCE_EVIDENCE.md`](audit/2026-11-13/P0_1_7_COMMUNITY_GOVERNANCE_EVIDENCE.md).


## License, dependency provenance, and SBOM (P0.1.8)

The project publishes Apache-2.0 in the repository-root `LICENSE` and scope/attribution information in `NOTICE`. `third_party/dependencies.json` is the machine-readable direct dependency registry; `tools/check_third_party.py` rejects unapproved licenses, mutable GitHub Action refs, missing registry entries, unregistered CMake dependencies, unsafe vendored paths, and vendored-file hash mismatches. The CTest gates are `third_party_policy` and `license_sbom_tooling`. The historical [SBOM run #13](https://github.com/tasimas-com/tgf/actions/runs/44089512739) passed on 2026-11-17 and uploaded an SPDX 2.3 JSON artifact. The current [SBOM run #180](https://github.com/tasimas-com/tgf/actions/runs/47684702034) passed on 6 December 2026. The inventory is repository-level/direct-dependency scope, not a recursive SBOM for upstream workflow actions, hosted images, OS packages, or compiler/Python distributions; see [THIRD_PARTY.md](THIRD_PARTY.md) and [ADR-0016](adr/0016-third-party-dependencies-and-sbom.md).


## MSVC preview versus stable Tier-1 policy (reviewed 2026-11-23)

The 23 November preview interpretation was superseded on 24 November after rechecking Microsoft's 16 November 14.52 GA/LTS announcement. The required MSVC Tier-1 pair is 14.52/14.51. The hosted `windows-2025` image reports Visual Studio 18.12.12412.261; `vswhere` exposes the instance as `VisualStudio.18.Release`, while its channel URI and setup-engine branch are Stable. The shared installer selects that exact instance, verifies the Stable channel URI and the Microsoft signature on `setup.exe`, and invokes servicing with the documented `VisualStudio.18.Stable` channel ID. It fails closed unless it finds the requested toolset directory. The old `VisualStudio.18.Release` servicing ID caused setup.exe to return `NoUpdate` without installing 14.51. After correcting the channel ID, CI exposed a second independent error: the explicit 14.51 component identifier had an invalid `.18.0` suffix. The Visual Studio 18.12 component catalogue names the component `Microsoft.VisualStudio.Component.VC.14.51.x86.x64`; the current workflow and policy checks now use that catalogued ID.


## MSVC 14.52/14.51 stable compiler matrix (reviewed 2026-11-24)

Microsoft's 16 November 2026 announcement designates MSVC 14.52 generally available and an LTS release. Visual Studio 2026 18.11 LTSC includes MSVC 14.52 and 14.50; the `windows-2025` hosted runner itself is Visual Studio 18.12 Stable. MSVC 14.51 remains the preceding Standard-support generation. TGF's matrix selects 14.52 and 14.51, with channel-aware side-by-side installation, signature verification, exact toolset discovery, compiler-banner verification, and CTest in Debug and Release. Do not mark P0.1.3.g or P0.1.4.g complete until the current commit's complete 14-job workflow has passed.

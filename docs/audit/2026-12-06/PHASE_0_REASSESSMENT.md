# TGF Phase 0 reassessment — 6 December 2026

**Repository:** [tasimas-com/tgf](https://github.com/tasimas-com/tgf)  
**Branch:** `main`  
**Audited source commit:** `eba16e4684d32435c4615bc10444ddec07bb1eaf`  
**Master checklist:** [`TODO.md`](../../../TODO.md)  
**Result:** **Phase 0 is not complete. Phase 1 remains blocked.**

## 1. Audit method and limits

This reassessment treats the task descriptions, Definition of Done, and Phase 0 exit criteria in the master TODO as normative. Existing checkbox states and previous audit conclusions were not accepted as proof.

The current repository tree, Phase 0 implementation and policy sources, public core headers and implementations, showcase checks/benchmarks, CMake configuration and presets, CTest registration, policy checkers and regression tests, GitHub Actions workflows, dependency inventory, ADR index and available ADRs, and active project documentation were reviewed against the requirements. The audit also checked the latest hosted workflow records for the audited commit.

This is a source/documentation and hosted-evidence review. No fresh local build or CTest execution was run in the audit environment. Hosted results are reported with their actual state; a workflow still running is not treated as a pass. No physical benchmark host, native hardware acceptance run, GUI competitor workload, or research spike is claimed.

## 2. Current hosted evidence

All four latest workflow records below target the audited commit.

| Workflow | Run | Result at audit time | Scope |
|---|---:|---|---|
| TGF CI | [#580](https://github.com/tasimas-com/tgf/actions/runs/47685000766) | **12/14 jobs complete successfully; 2 in progress** | GCC 15/16, LLVM Clang 22/23, AppleClang, and MSVC 14.52 lanes passed; both MSVC 14.51 jobs remain in progress. Runs #568 and #579 were cancelled by later documentation commits. |
| TGF Source Quality | [#506](https://github.com/tasimas-com/tgf/actions/runs/47685000789) | **In progress; 0/2 completed at latest check** | LLVM 22 and 23 formatting, clang-tidy, and strict IWYU lanes. Earlier #494 passed on the prior commit. |
| TGF SBOM | [#181](https://github.com/tasimas-com/tgf/actions/runs/47685000895) | **Passed** | Third-party policy and SPDX 2.3 generation workflow. |
| TGF Build Performance | [#186](https://github.com/tasimas-com/tgf/actions/runs/47685000812) | **Passed** | Clean/incremental build budgets and public-header cost reporting. |

The current compiler policy remains MSVC 14.52/14.51, Clang 23/22, and GCC 16/15. The current official release information checked during this audit supports those major-generation choices: MSVC 14.52 is GA/LTS and the 14.53 line is still Preview; GCC 16.2 and 15.3 are the latest released supported branches while GCC 17 is in development; LLVM 23.1.7 and 22.1.8 are the current two release lines. See Microsoft's [14.52 GA/LTS announcement](https://devblogs.microsoft.com/cppblog/msvc-build-tools-version-14-52-now-generally-available/), the [GCC release page](https://gcc.gnu.org/releases.html), and the [LLVM release page](https://llvm.org/).

## 3. Phase 0 task reassessment

### P0.1 — Repository and tooling

| Task | Reassessed status | Evidence and remaining boundary |
|---|---|---|
| P0.1.1 Repository layout | **Complete** | Required top-level module, sample, benchmark, test, documentation, third-party, tooling, and CMake roots exist. Future GUI modules are architecture placeholders; P0.1.1 asks for the repository layout, not finished module implementations. |
| P0.1.2 CMake presets | **Complete** | Configure/build/test presets cover Debug, Release, RelWithDebInfo, profiling, and the required sanitizer modes. `tools/check_presets.py` verifies required preset presence, settings, uniqueness, and configure/build/test references; it is a required CTest entry. Compiler-aware sanitizer selection is centralized in CMake. |
| P0.1.3 Compiler policy and source quality | **Partial** | The C++20 policy, manifest-to-CI matrix checker, warnings-as-errors defaults, formatter, clang-tidy, IWYU, and their regression checks are present. The current Source Quality run passed 2/2. The current 14-job CI run has only 12 completed successes because both MSVC 14.51 jobs remain in progress. Do not close the task until both finish successfully and the completed run is retained. |
| P0.1.4 Hosted CI and benchmark-runner infrastructure | **Partial** | Cross-platform Debug/Release matrix, build cache, per-job CTest log upload, nightly benchmark workflow, fail-closed host preflight, inventory collector, unit tests, and operator runbook exist. The current compiler matrix is still running its two MSVC 14.51 jobs. Physical-host procurement, registration, pinned-frequency operation, and thermal validation remain explicitly owner-waived; no live physical runner or benchmark result is claimed. |
| P0.1.5 Coding standard | **Complete** | `docs/CODING_STANDARD.md` defines naming, formatting, ownership/lifetime, error handling, and API/ABI stability contracts. `tools/check_coding_standard.py` checks required sections/contracts and alignment with formatter/tidy policy; CTest requires it. |
| P0.1.6 Dependency DAG | **Complete** | `tools/check_deps.py` enforces the normative dependency table, public-header-only consumer edges, canonical includes, RHI isolation, symlink boundaries, and fail-closed handling of uninspectable includes and paths. Positive/negative fixtures are registered in CTest. The dated 13 November evidence report records the 14-job hosted matrix and artifact inspection. |
| P0.1.7 Contributor/governance files | **Complete** | Contributor guide, Code of Conduct, issue forms, PR template, ADR template/index, README links, and a required community-governance CTest guard exist. GitHub's repository-level reporting setting is correctly documented as an external configuration, not a repository file. |
| P0.1.8 License/SBOM/third-party policy | **Complete** | Apache-2.0 LICENSE/NOTICE, fail-closed third-party registry/policy, immutable action/tool revisions, vendored-file provenance checks, SPDX 2.3 generator, CTest regression suite, and SBOM workflow exist. Current run #169 passed. The documented SBOM boundary is direct repository dependencies, not recursive inventory of runner images, OS packages, compilers, or transitive code inside upstream Actions. |
| P0.1.9 Build-time/header-cost tracking | **Complete** | Clean and incremental build budgets, incremental-probe verification/restoration, isolated public-header compilation, Clang time-trace reporting, regression tests, and hosted workflow exist. Current run #174 passed. This measures build/compiler cost, not GUI runtime performance. |

The benchmark-host waiver is not evidence of a physical benchmark result. The repository-side preflight, inventory, test, workflow gate, and runbook are delivered; the physical runner remains intentionally unoperationalized under the owner's recorded waiver.

### P0.2 — Existing asset audit

| Task | Reassessed status | Findings |
|---|---|---|
| P0.2.1 Inventory scaffold and ImGui-derived fork | **Not started** | The current repository contains the `tgf::core` implementation and future-module placeholders, but no historical asset inventory identifying the earlier scaffold/fork files, provenance, shaders, platform glue, RHI sketches, or tests. Absence of ImGui source from the current tree does not decide what happened to earlier assets. |
| P0.2.2 Keep/rewrite/delete decisions and ADR-0018 | **Not started** | ADR-0018 and per-module disposition records are absent. |
| P0.2.3 Lessons learned | **Not started** | `docs/lessons.md` is absent; the requested consolidated engineering lessons are not delivered. |

### P0.3 — Benchmark and comparison harness

| Task | Reassessed status | Findings |
|---|---|---|
| P0.3.1 Reference hardware/OS tiers | **Partial** | The benchmark-runner setup guide describes host requirements, but there is no complete reference-tier specification for the required 4K/144 Hz/mixed-DPI rig and native Wayland machine. |
| P0.3.2 Identical scenarios | **Partial** | S1–S15 are written in the plan. They are not implemented as cross-framework workloads and have no validated equal-visual/equal-DPI fixtures. |
| P0.3.3 Metrics and statistical method | **Not started** | Runtime frame-time distributions, CPU/GPU time, RSS/VRAM, latency measurement procedure, noise floor, and statistical comparison method are not delivered as a complete suite. |
| P0.3.4 Tiered competitor baselines | **Partial** | Tier A/B/C strategy is specified, but there are no measured Tier-A competitor baselines or fairness-qualified comparative results. |
| P0.3.5 Result store/dashboard/regression gate | **Partial** | `tgf_showcase --json` emits local core-smoke data. It is not a persistent comparative result store, dashboard, or statistically meaningful regression gate. |
| P0.3.6 Published baseline/fairness report | **Not started** | No report establishes competitor strengths, measured TGF targets, or fairness across visuals, DPI, presentation mode, and release configuration. |

The eight functions in `samples/showcase/bench_core.cpp` are explicitly described by their source comment as smoke-level core microbenchmarks to be replaced by P0.3. They measure core operations, not the GUI scenarios or competing frameworks. `benchmarks/README.md` also states that the P0.3 harness is not started. The separate P0.1.9 build-time workflow must not be counted as runtime GUI benchmarking.

### P0.4 — Research spikes

| Task | Reassessed status | Findings |
|---|---|---|
| P0.4.1–P0.4.10 | **Not started** | No completed measured spike reports were found for retained-tree storage, layout, vector rendering, text, present latency, damage presentation, threading, embedded viewport, RHI build-vs-adopt, or host integration. |
| P0.4.11 Numeric-domain spike | **Partial** | Core checks cover integer sample-time precision and camera-relative conversion at 100 hours / 192 kHz. They do not demonstrate float-GPU rendering, node-canvas zoom of 10^6, or gigapixel-canvas tile/seam correctness. |
| P0.4.12 Accessibility data-model spike | **Not started** | No retained-tree UI Automation / NSAccessibility / AT-SPI dirty-update spike, including virtualized-list validation, was found. |
| P0.4.13 Real-time-safety spike | **Not started** | No real audio-callback integration measuring blocking, priority inversion, and page faults was found. |

### P0.5 — ADRs, estimates, and first reference application

**Partial.** The current tree contains five standalone ADRs: ADR-0012, ADR-0016, and ADR-0028–0030. Only ADR-0012 and ADR-0016 correspond to entries in the planned ADR-0001–0027 range. Most planned decisions, Phase 1–13 estimates, and the first reference-application decision remain incomplete. The ADR template and index are governance infrastructure, not substitutes for the missing decision records.

## 4. Phase 0 disposition

The tasks that remain fully delivered are P0.1.1, P0.1.2, and P0.1.5–P0.1.9. P0.1.3 and P0.1.4 remain partial pending the two current MSVC 14.51 jobs. The benchmark-host sub-items remain owner-waived as explicitly documented.

**Phase 0 exit criteria are not met.** The asset inventory and decisions, comparative benchmark harness and Tier-A baselines, most research spikes, and most planned ADRs are missing. The repository and CI being healthy does not satisfy those independent exit criteria. **Do not start Phase 1.**

## 5. Documentation reconciliation

This reassessment is the current Phase 0 audit record. The root `TODO.md` remains the canonical task checklist. The README, status ledger, compiler policy, CI policy, design baseline, build-performance and SBOM evidence pages, benchmark README, and audit index are updated to point to this reassessment and distinguish current hosted evidence from historical runs.

No production C++ implementation or workflow configuration was changed by this documentation reassessment. The current verification remains in progress: two MSVC 14.51 jobs in CI run #580 and both LLVM source-quality lanes in run #506. After they complete, re-audit the run result before changing P0.1.3.g or P0.1.4.g to complete.


## 6. Follow-up hosted status after documentation reconciliation

The initial audit commit `eba16e4684d32435c4615bc10444ddec07bb1eaf` triggered CI run #568, which was cancelled by subsequent documentation commits after 12/14 jobs had completed successfully; the two MSVC 14.51 jobs did not complete in that run. Runs #568 and #579 were cancelled by subsequent documentation commits. The current [CI run #580](https://github.com/tasimas-com/tgf/actions/runs/47685000766) on documentation commit `64b0dd9976399c426e9e5e6bc8edc0c06cc2dd16` has 12/14 jobs complete successfully; both MSVC 14.51 jobs remain in progress. [Source Quality run #506](https://github.com/tasimas-com/tgf/actions/runs/47685000789) is still in progress with 0/2 jobs completed. [SBOM run #181](https://github.com/tasimas-com/tgf/actions/runs/47685000895) and [Build Performance run #186](https://github.com/tasimas-com/tgf/actions/runs/47685000812) passed on that commit. The compiler and source-quality gates therefore remain partial; no checkbox was closed based on an incomplete or cancelled workflow.


## 7. Follow-up hosted verification — 7 December 2026

The audit-time workflow state in Sections 2–6 is retained as a dated 6 December snapshot. A subsequent run on the current `main` code commit, `f225391f0b26d0462d9ce76a272ed7b1b7c08b04`, resolved the pending compiler/source-quality checks:

| Workflow | Run | Result | Evidence |
|---|---:|---|---|
| TGF CI | [#591](https://github.com/tasimas-com/tgf/actions/runs/47690376369) | **14/14 passed** | Seven compiler targets × Debug/Release. Every configure/build/CTest step passed with `TGF_WARNINGS_AS_ERRORS=ON`; all 14 CTest log artifacts uploaded. |
| TGF Source Quality | [#517](https://github.com/tasimas-com/tgf/actions/runs/47690376341) | **2/2 passed** | LLVM 22 and 23 formatting, clang-tidy, and strict IWYU lanes. clang-format checked all 29 repository-owned C/C++ source files. |
| TGF SBOM | [#192](https://github.com/tasimas-com/tgf/actions/runs/47690376404) | **Passed** | SPDX 2.3 and third-party policy workflow. |
| TGF Build Performance | [#197](https://github.com/tasimas-com/tgf/actions/runs/47690376442) | **Passed** | Clean/incremental build budgets and public-header cost reporting. |

The Windows logs directly verify the formerly pending 14.51 lane. The selected compiler was `cl.exe 19.51.36263.0` with `VCToolsVersion=14.51.36231`; the side-by-side installation was created by importing a one-component `.vsconfig` into the verified Visual Studio 2026 18.12 Stable instance. Both Debug and Release built successfully and each passed **18/18** CTest cases. The 14.52 lanes verified `cl.exe 19.52.37029.0` with `VCToolsVersion=14.52.37025` and also passed Debug/Release builds and CTest.

**Updated P0.1 disposition:** P0.1.3.a–g is **Complete**. The compiler policy/manifest, C++20 baseline, warnings-as-errors defaults, clang-format, clang-tidy, IWYU, compile database export, regression checks, and current full hosted matrix now have both implementation and completed hosted evidence. P0.1.4.g's cross-platform compiler-matrix evidence is also complete, but **P0.1.4 remains Partial** because the physical pinned-frequency benchmark host, thermal validation, live self-hosted runner, and dedicated-host first run remain owner-waived and gated. No physical-host benchmark result is claimed.

The official compiler-generation review remains: MSVC 14.52 is GA/LTS and 14.51 is the preceding supported generation; GCC 16.2 and 15.3 are the latest released supported branches; official LLVM release tags are 23.1.7 and 22.1.8. The LLVM 23 source-quality lane in run #517 used the apt.llvm.org 23.1.8 package snapshot; it is distinguished from the official upstream release tag.

This follow-up changes no Phase 0 findings outside P0.1.3 and P0.1.4.g. P0.2 remains not started, P0.3 remains partial/not started as specified in the table, P0.4 remains mostly not started with P0.4.11 partial, and P0.5 remains partial. **Phase 0 exit criteria are still unmet; Phase 1 remains blocked.**
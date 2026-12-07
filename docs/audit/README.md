# TGF source audit archive

The `2026-10-14/` directory contains the evidence package for the audit of the exact
`tgf-project.tar.gz` snapshot supplied on 14 October 2026:

- `TGF_AUDIT_REPORT.md` — full findings, verification results, code-level risks, and the
  272-entry task-by-task assessment.
- `TGF_TASK_AUDIT.csv` — machine-readable task assessment with evidence/gap notes.

These two files are a **historical snapshot** of the audit, not a live status ledger. Their
TODO line numbers refer to the input TODO revision as audited. The canonical, updated task
status is now in the root `TODO.md`; the current project summary is `docs/STATUS.md`.

The 14 October audit predates later repository work. Its note about `tools/check_deps.py`
and the bindings-dependency inconsistency describes the state at that historical capture only.
P0.1.6 was subsequently completed: the checker now has broad positive/negative module-edge
and symlink-boundary regression fixtures, mandatory CTest integration, and hosted 14-job
matrix evidence. See [`P0_1_6_DEPENDENCY_DAG_EVIDENCE.md`](2026-11-13/P0_1_6_DEPENDENCY_DAG_EVIDENCE.md).


The first safety-remediation implementation is documented in [`2026-10-14/TGF_CORE_REMEDIATION.md`](2026-10-14/TGF_CORE_REMEDIATION.md). The subsequent tagged-memory diagnostics and their current verification are documented in [`2026-10-14/TGF_MEMORY_DIAGNOSTICS.md`](2026-10-14/TGF_MEMORY_DIAGNOSTICS.md). The original audit report and CSV remain the immutable baseline for the supplied archive.

The Revision 13 hosted-CI preparation and local verification are documented in
[`2026-10-15/TGF_CI_REMOTE_EXECUTION_PREP.md`](2026-10-15/TGF_CI_REMOTE_EXECUTION_PREP.md).
This report records the Windows MSVC/Ninja cache correction and distinguishes local checks
from the still-pending GitHub-hosted Actions execution.


## Historical Phase 0 reassessment — 18 November 2026

[`2026-11-18/PHASE_0_REASSESSMENT.md`](2026-11-18/PHASE_0_REASSESSMENT.md) records the independent re-read of the current `tasimas-com/tgf` code, CMake/test infrastructure, workflows, policy scripts, ADRs, and task requirements. It deliberately does not rely on the prior checkbox states. Its findings supersede earlier status summaries where later implementation or newly current toolchain releases changed the assessment. The original 14 October report and CSV remain immutable historical snapshots.


## Current Phase 0 reassessment — 6 December 2026

[`2026-12-06/PHASE_0_REASSESSMENT.md`](2026-12-06/PHASE_0_REASSESSMENT.md) is the current independent task-by-task reassessment. It reviews the current repository source, policy/test infrastructure, workflows, documentation, and hosted evidence without relying on checkbox states. It supersedes the 18 November status assessment where the current tree or newer workflow evidence changes the conclusion. The 6 December audit-time workflow states are historical snapshots, superseded by the 7 December hosted-evidence follow-up. CI run #591 passed all 14/14 current compiler matrix jobs; Source Quality run #517 passed 2/2 LLVM lanes; SBOM run #192 and Build Performance run #197 passed. P0.1.3 is complete and P0.1.4.g is complete; P0.1.4 overall remains partial because its physical benchmark-host and self-hosted-runner operation is owner-waived and gated. The 14 October source archive and 18 November report remain historical records.

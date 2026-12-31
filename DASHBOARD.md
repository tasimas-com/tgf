# TGF benchmark dashboard

Newest first. Times in ms. Shared CI machines are noisy.

| commit | cpu_clear_1080p_ms | arena_100k_allocs_ms | hash_100k_lookups_ms | transform_100k_points_ms | cpu_first_frame_ms | d3d11_first_frame_ms | peak_working_set_mb | library_size_kb |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 685e45d | 0.122 | 0.401 | 0.83 | 0.034 | 3.975 | 13.059 | 25.02 | 124.5 |
| eca1fba | 0.083 | 0.325 | 0.561 | 0.029 | 3.077 | 9.864 | 24.94 | 123.5 |
| 3ac0694 | 0.083 | 0.325 | 0.562 | 0.029 | 3.079 | 10.275 | 24.95 | 71.0 |
| dcf6ac9 | 0.062 | 0.229 | 0.398 | 0.024 | 3.529 | 9.729 | 23.96 | 51.5 |
| 56f761c | 0.116 |  |  |  | 3.968 | 12.168 | 22.79 | 20.0 |

## Latest against budgets

| metric | value | budget | status |
| --- | --- | --- | --- |
| cpu_first_frame_ms | 3.975 | 150 | pass |
| d3d11_first_frame_ms | 13.059 | 150 | pass |
| library_size_kb | 124.5 | 3072 | pass |

# TGF benchmark dashboard

Newest first. Times in ms. Shared CI machines are noisy.

| commit | cpu_clear_1080p_ms | cpu_first_frame_ms | d3d11_first_frame_ms | peak_working_set_mb | library_size_kb |
| --- | --- | --- | --- | --- | --- |
| 56f761c | 0.116 | 3.968 | 12.168 | 22.79 | 20.0 |

## Latest against budgets

| metric | value | budget | status |
| --- | --- | --- | --- |
| cpu_first_frame_ms | 3.968 | 150 | pass |
| d3d11_first_frame_ms | 12.168 | 150 | pass |
| library_size_kb | 20.0 | 3072 | pass |

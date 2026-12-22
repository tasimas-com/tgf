# Testing for weak computers with a $0 budget

| What | Free way to test it | What it does not prove |
| --- | --- | --- |
| No usable GPU | CPU rasterizer and D3D11 WARP (CI runners use these) | Old GPU driver bugs |
| Few cores | `tgf_bench --weak` pins the process to 2 logical cores | Slow clocks, small caches |
| Little RAM, old OS install | A VirtualBox VM limited to 2 GB and 1-2 CPUs (Windows may run unactivated for testing; check its license terms) | Real old hardware |
| Real old hardware | Ask friends, family or a university lab to run `tgf_bench.exe` and send the output | Nothing: this is the real test |

Before claiming "runs on the weakest computers", collect results from at least 3 real old machines.

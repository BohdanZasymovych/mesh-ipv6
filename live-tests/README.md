# live-tests: mesh tests on real boards

Results and scripts of the tests from [docs/mesh-tests.pdf](../docs/mesh-tests.pdf), one folder per test. Board numbers and firmware: [docs/boards.md](../docs/boards.md).

| Folder | Test |
|---|---|
| [test1/](test1/) | Distance calibration: how far apart to place the routers |
| [test2/](test2/) | Relay failure in the diamond: convergence time |
| [test3/](test3/) | A router moves away and back: route switching time |
| [test4/](test4/) | Leader failure: time without a Leader, new Leader election |

Each test folder holds its `README.md` (what to do, results), its scripts and its raw logs.

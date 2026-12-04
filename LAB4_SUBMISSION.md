# CSE 220 Lab 4 Submission — Hybrid Two-Level Prefetcher

## Custom Prefetcher Source Files
- `src/prefetcher/`: Custom L1 Two-Delta Stride + L1 Indirect Pair Table (`conf >= 5`, 4 KB page check) and L2 MLC 2DC signature path prefetcher with 8,192-cycle accuracy throttling
- `src/CMakeLists.txt`: Build targets for custom prefetcher modules

## Experiment Descriptor
- `lab4_submission/lab4_partc.json`: Final Part C Scarab-infra experiment JSON descriptor

## Build & Run
1. Build Scarab (`./sci --build-scarab` or `make opt` inside `src/`).
2. Run simulation using `lab4_submission/lab4_partc.json` across the 59 SPEC2017 `rate_int_v2` SimPoints.

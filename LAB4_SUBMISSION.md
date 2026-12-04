# CSE 220 Lab 4 Submission — Hybrid Two-Level Prefetcher

## Custom & Modified Prefetcher Files
- `src/prefetcher/pref_indirect.c` (Added): Custom hybrid indirect prefetcher implementation (L1 Two-Delta Stride + Indirect Memory Prefetcher pair table)
- `src/prefetcher/pref_indirect.h` (Added): Header declarations and hardware table structures for `pref_indirect`
- `src/prefetcher/pref_common.c` (Modified): Registers and invokes the custom prefetcher within Scarab's common prefetcher interface
- `src/prefetcher/pref_table.def` (Modified): Adds the custom prefetcher definition to Scarab's prefetcher lookup table

## Experiment Descriptor
- `lab4_submission/lab4_partc.json`: Final Part C Scarab-infra experiment JSON descriptor

## Build & Run
1. Build Scarab (`./sci --build-scarab` or `make opt` inside `src/`).
2. Run simulation using `lab4_submission/lab4_partc.json` across the 59 SPEC2017 `rate_int_v2` SimPoints.

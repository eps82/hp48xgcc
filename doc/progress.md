# `hp48xgcc` Modernization Progress Log

Tracking progress against the roadmap in [`doc/feasibility.md`](feasibility.md).

## Phase Status Overview

| Phase | Description | Status | Notes |
| :---: | :--- | :--- | :--- |
| **Phase 0** | Repository scaffolding, directory layout & CMake presets | **Complete** | Top-level CMake, presets for MSVC x64/x86 & Linux GCC/Clang, overlay layout over pristine `gcc-2.7.2/` & `hp48xgcc-1.0.2-source/`. |
| **Phase 1** | Modernize binutils (`class`, `clld`, `objdump`) — C++17, remove `LKV`, fixed-width `.o`/`.slo` | Pending | Next milestone. |
| **Phase 2** | Bring up GCC 2.7.2 + fixed `config-saturn` via CMake (Win32 MSVC & Linux `x86_64`) | Pending | Overlay `src/gcc/` over `gcc-2.7.2/`. |
| **Phase 3** | Native 64-bit Windows (`x64` MSVC `LLP64`) hardening for GCC core | Pending | `intptr_t` / 64-bit `HOST_WIDE_INT` audit + bit-for-bit parity check. |
| **Phase 4** | Target runtime libraries, clean `libgcc1` & automated Saturn emulator tests | Pending | Re-implement missing `libgcc1` helpers cleanly; reuse `kasm` emulator harness. |
| **Phase 5** | HP49G target support (`rom_hp49.h`, `GCCLDD49`, `"HPHP49-C"`, `libgraph`) | Pending | Verified against `kasm/kasm/share/entry49.a`. |
| **Phase 6** | Linux verification, CI & polish | Pending | GitHub Actions matrix (MSVC `x64` + Ubuntu `x86_64`). |

---

## Phase 0 Log
- Verified pristine upstream `gcc-2.7.2/` (1,032 tracked files, includes pre-generated `c-parse.c`, `bi-parser.c`, `c-gperf.h`) and untouched `hp48xgcc-1.0.2-source/`.
- Created modernized parallel tree under `src/` (`binutils/`, `gcc/`, `target/`) and `tests/` (`unit/`, `samples/`, `emu/`).
- Adopted an **overlay architecture** for `src/gcc/`: unmodified upstream files remain untouched in `gcc-2.7.2/`, while Saturn backend files live in `src/gcc/config/saturn/`, host configs in `src/gcc/config/host/`, and patched GCC files in `src/gcc/overrides/`.
- Added root `CMakeLists.txt`, component `CMakeLists.txt` scaffolds, `CMakePresets.json` (VS 2026 x64/x86, VS 2022 x64, Linux GCC/Clang x64), and updated `.gitignore`.
- Verified `cmake --preset win-msvc-x64` configures cleanly on Windows MSVC.

---
title: Performance
section: Project
nav_order: 1
---
Telnetica aims to start fast and to stay small and quiet while you play. These are the targets for Phase 1 and the latest measurement.

## Targets

- Start: under 300 ms from launch to the first painted window.
- Idle with one session and 10,000 lines of scrollback: under 40 MB resident memory, and the CPU close to zero.

## Latest measurement

Measured on 19 December 2026 on an Apple M1 with 16 GB of memory and macOS 27.2.1, with other applications open. Build: `releasedbg` (optimised, with debug symbols).

| Measure | Result | Target |
|---|---|---|
| Start, median of 10 launches | 289 ms | under 300 ms |
| Start, slowest launch (the first one) | 477 ms | |
| Resident memory, idle, 10,000 lines | 31.3 MB | under 40 MB |
| Physical footprint, idle, 10,000 lines | 48 MB | |
| CPU, idle | 0.0% | close to zero |

The start time is measured by the app itself, from the start of the process to the first idle moment after the window is shown. The first launch after a build is slower because the system has not cached the program yet. The physical footprint, as macOS's `footprint` tool reports it, also counts graphics memory such as the window's drawing buffers, which resident memory leaves out. The target is set on resident memory.

## How to measure

On a Mac, from the repository folder:

```
xmake f -m releasedbg -y
xmake build telnetica telnetica-testmud
tools/measure-footprint.sh
```

The script starts the [test MUD](/reference/test-mud.html), launches Telnetica ten times with an empty configuration and prints each start time. Then it connects once, receives 10,000 lines from the `flood` scenario, waits 30 seconds and prints the resident memory, the physical footprint and the CPU use. Set `TELNETICA_DEMO_PORT` to use a port other than 4000. Telnetica opens in the background and does not take the focus.

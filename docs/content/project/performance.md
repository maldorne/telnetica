---
title: Performance
section: Project
nav_order: 2
---
Telnetica aims to start fast and to stay small and quiet while you play. These are the targets and the latest measurement.

## Targets

- Start: under 300 ms from launch to the first painted window.
- Idle with one session and 10,000 lines of scrollback: a physical footprint under 50 MB, and the CPU close to zero.

## Latest measurement

Measured on 30 December 2026, at the end of Phase 2, on an Apple M1 with 16 GB of memory and macOS 27.3, with other applications open. Build: `releasedbg` (optimised, with debug symbols). The Phase 1 release (0.1.1) was measured the same day on the same Mac for comparison.

| Measure | Phase 2 | 0.1.1 | Target |
|---|---|---|---|
| Start, median of 10 launches | 284 ms | | under 300 ms |
| Start, slowest launch | 300 ms | | |
| Physical footprint, idle, 10,000 lines | 45 MB | 44 MB | under 50 MB |
| Resident memory, idle, 10,000 lines | 120 MB | 110 MB | |
| CPU, idle | 0.0% | 0.0% | close to zero |

The start time is measured by the app itself, from the start of the process to the first idle moment after the window is shown. The first launch after a build is slower because the system has not cached the program yet.

The physical footprint, as macOS's `footprint` tool reports it, is the memory the app itself uses, graphics buffers included. Resident memory also counts the pages of the system's shared libraries the app touches, which belong to every app at once; since macOS 27.3 that share is much larger (0.1.1 measured 31.3 MB resident on macOS 27.2.1 and 110 MB now, with the same footprint), so the target is set on the physical footprint.

## How to measure

On a Mac, from the repository folder:

```
xmake f -m releasedbg -y
xmake build telnetica telnetica-testmud
tools/measure-footprint.sh
```

The script starts the [test MUD](/reference/test-mud.html), launches Telnetica ten times with an empty configuration and prints each start time. Then it connects once, receives 10,000 lines from the `flood` scenario, waits 30 seconds and prints the resident memory, the physical footprint and the CPU use. Set `TELNETICA_DEMO_PORT` to use a port other than 4000. Telnetica opens in the background and does not take the focus.

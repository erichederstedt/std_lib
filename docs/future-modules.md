# Future modules

These are candidates for later work. The [project TODO](../TODO.md) tracks the current plan.

| Module | Purpose | Priority when revisited |
| --- | --- | --- |
| `bits.h` | Bit operations, alignment and power-of-two helpers | High |
| `set.h` | Generic hash set using the map implementation | High |
| `clock.h` | Monotonic time, timestamps and benchmarking | High |
| `log.h` | Logging with severity levels and source locations | Medium |
| `random.h` | Seeded, reproducible pseudorandom numbers | Medium |
| `queue.h` | Circular buffers and FIFO queues | Medium |
| `pool.h` | Fixed-size allocations with individual reuse | Medium |
| `args.h` | Command-line argument parsing | Medium |
| `thread.h` | Cross-platform threading and synchronization | Lower |
| `json.h` | Arena-based JSON parsing and serialization | Lower |

Use header names that avoid collisions with standard C headers, particularly `<time.h>`.

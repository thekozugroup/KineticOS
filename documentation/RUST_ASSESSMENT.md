# Would Rust prevent "out of memory" reboots on KineticOS?

Short answer: no. Rust would remove a class of bugs that can cause leaks and memory corruption, but the "out of memory" reboot on a Flipper Zero is almost always a budget problem, not a safety problem. KineticOS should keep its on-device apps in C, fix the leaks and held memory that do exist (done in this pass), and measure the heap on the device so that the next OOM has a cause attached to it.

## What actually happens on an OOM

The Furi `malloc` never returns `NULL`. It is a thin wrapper around the FreeRTOS heap (`furi/core/memmgr.c`), and the heap allocator ends with:

```c
furi_check(pvReturn, xWantedSize ? "out of memory" : "malloc(0)");
```

(`furi/core/memmgr_heap.c`, in `pvPortMalloc`). So any allocation that cannot be satisfied crashes the whole device with "out of memory" and it reboots. There is no recoverable failure path for an app to take, which is also why adding `if(ptr == NULL)` checks to KineticOS code would be dead code.

The heap is one region of the application core's SRAM1. In the current build it runs from `__heap_start__` (0x20001500) to `__heap_end__` (0x2002FC00), about 186 KB, and every service (GUI, storage, Bluetooth, desktop, notification, loader, power) allocates from it before an app starts. The radio coprocessor's memory is separate and not part of this budget. A request fails when it is larger than the **largest single free block**, and that can be much smaller than the total free heap when the heap is fragmented. A 12 KB request can crash a device that reports 30 KB free.

That gives three ways to hit an OOM:

1. **Leaks**: memory that is never freed, so free heap ratchets down with every use until something fails.
2. **Peak demand**: an app or a protocol worker legitimately needs more memory at one moment than is free, for example a large file parsed into memory, a big RAW capture, or two workers running together.
3. **Fragmentation**: enough memory is free in total, but not in one piece. Long-lived allocations made between short-lived ones split the heap. `realloc` makes this worse here because the Furi version always allocates a new block before freeing the old one, so growing a string or buffer needs both sizes at once.

## What Rust would buy

Rust's ownership model makes leak type 1 harder to write. Values are freed when their owner goes out of scope, early returns cannot skip a `free`, and the borrow checker rules out use-after-free and double-free. Those last two are corruption bugs that sometimes show up as heap assertion crashes and get mistaken for OOM. For app code with many early-return paths, that is a real benefit.

## What Rust would not buy

- **It does not shrink the budget.** A Rust app that needs 40 KB at peak needs 40 KB at peak. Type 2 is unchanged.
- **It does not prevent fragmentation.** Rust's `alloc` crate on this target would call the same `pvPortMalloc`. `Vec` and `String` grow through `realloc`, which is exactly the pattern that fragments this heap. Avoiding it takes the same discipline as in C: fixed-size buffers, `with_capacity`, allocate once at start, free in reverse order.
- **It still leaks.** `Rc` cycles, `mem::forget`, `Box::leak` and long-lived collections that only grow are all safe Rust. Ownership guarantees memory is freed when the owner dies, not that the owner dies.
- **It does not cover most of the code.** Every KineticOS app spends most of its memory inside C firmware: GUI view models, storage, NFC and Sub-GHz workers, flipper_format, the BLE stack. A Rust app calls the same C APIs through `unsafe` FFI, and the C side's allocations follow C rules.
- **An allocation failure is still a crash.** Rust's default response to a failed allocation in `no_std` is to abort, which on this device is the same reboot.

## Toolchain reality for this tree

This repository has no Rust support. A search of `scripts/fbt`, `scripts/fbt_tools`, `site_scons`, `targets/`, `.github/`, `SConstruct`, `firmware.scons` and `fbt_options.py` finds no reference to Rust or Cargo. Firmware and FAPs are built by fbt with `arm-none-eabi-gcc`, against SDK API version 88.2 (`targets/f7/api_symbols.csv`).

Flipper Devices ships no official Rust toolchain or SDK binding for the Flipper Zero. The main community option is `flipperzero-rs`, which builds FAPs for the `thumbv7em-none-eabihf` target from generated bindings. Each release is pinned to a specific Flipper SDK API version, it is built outside fbt, and it would not see KineticOS's own exported symbols or its fork-specific API changes without regenerating bindings. Adopting it would mean a second build system, a binding-regeneration step on every SDK bump, and FAP binaries that link the Rust core library on top of the C runtime, which costs flash on the SD card and RAM at load time. That is a large, permanent cost for a benefit that only covers the smallest of the three OOM causes.

## Recommendation

Keep on-device apps in C. Rust is a reasonable choice for off-device tooling, such as the companion app or capture pipeline, where the standard library and a normal allocator exist.

For the firmware, these cheaper measures address all three OOM causes:

1. **Audit and fix leaks and held memory** in first-party code. This pass did that for the NFC and LFRFID Kinetic views and scenes, the desktop changes, the T9 text input and every app in `applications_user/`. The findings were memory held longer than needed and per-frame allocation, not unbounded leaks; see the commit for details.
2. **No allocation in draw callbacks.** Draw callbacks run several times a second. Allocating a `FuriString` there and freeing it at the end does not leak, but it churns the heap at the same time as other threads allocate, which encourages fragmentation. The Kinetic list and status views now keep one scratch string in their model, allocated with the view.
3. **Fixed-size buffers for anything that grows with input.** The Signal Lock RAW ring is a fixed 4096-entry array, IR captures are capped at 512 timings, saved-item lists are capped at 64 entries, and the icon maps stop reading at a size limit. New code should follow the same rule: every buffer that depends on user data or radio input has a stated maximum.
4. **Free large buffers as soon as the screen that needs them closes**, not at app exit, so that protocol workers started next (emulation, writing) get the memory.
5. **Measure on the device** with the memory watchdog below.

## The memory watchdog

The Furi heap API this needs is exported to apps: `memmgr_get_free_heap`, `memmgr_get_minimum_free_heap`, `memmgr_get_total_heap` and `memmgr_heap_get_max_free_block` (all marked `+` in `api_symbols.csv`). The `free` CLI command reports the same numbers over USB.

KineticOS now has two parts:

- **Memory app** (`applications_user/kinetic_memory`, Tools > Memory). A portrait Kinetic kit screen that refreshes twice a second and shows free heap, the largest free block, the lowest free heap since boot and the total heap, with a usage bar and a status chip: Healthy, Low (under 20 KB free) or Tight (largest block under 12 KB). OK turns logging on or off. Up writes a snapshot line to the log.
- **Desktop hook** (`applications/services/desktop/desktop.c`). When logging is on (the app creates `/ext/apps_data/kinetic_memory/watch`), the desktop appends one line to `/ext/kinetic-mem.log` when an app starts and when it exits:

  ```
  183020 start free=98312 min=61200 blk=86016
  241877 exit free=98100 min=52344 blk=85920 d=-212
  ```

  `d=` is the change in free heap from that app's start to its exit. The start sample is taken after the desktop unloads its animation and the exit sample before it reloads it, so both measure the same desktop state. A value that stays negative across repeated runs of the same app is a leak. A one-off negative value after the first launch is usually a service allocating something on first use and keeping it on purpose, such as a record or worker opened for the first time since boot. A falling `min=` shows which app pushes peak demand, and a `blk=` far below `free=` shows fragmentation.

  The log restarts once it passes 16 KB, so it cannot fill the SD card. With logging off, the hook costs one file-exists check per app start and exit.

A Settings > System > Memory entry would only need to launch this app. That entry lives in the stock Settings app, which is outside this change.

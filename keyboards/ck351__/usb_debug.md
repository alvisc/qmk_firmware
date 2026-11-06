# CK351 USB crash investigation

## Cause and tested fix

The captured ISR entry status was `0x80010012`: SETUP and the hardware
slot 0 endpoint event were pending together. SETUP started a new EP0 IN
transfer before the dispatcher processed the old slot 0 OUT event.
EP0 was in `USB_EP0_IN_TX`, with its receiving bit clear. Because EP0 IN
and OUT share a union, OUT interpreted the flash transmit buffer as a
receive buffer. The SRAM guard prevented the write.

The dispatcher now clears both EP0 endpoint event flags after clearing the
ready flags and before invoking the SETUP callback, and removes these events
from its local snapshot. Other endpoints are unaffected. New EP0 events after
the callback remain pending for the next ISR.

The user tested 500 iterations of descriptor queries and Raw HID commands,
with concurrent typing in a keyboard tester: zero guard hits, frozen flag zero,
77,673 recorded events. A later test with the post-callback cleanup disabled
also reported zero guard hits and frozen flag zero. The NUC123 ER_6000 reference
is not evidence of a NUC121 hardware erratum.

## Isolated request results

With `CK351_USB_LEGACY_SETUP_ERROR_CLEANUP` disabled, the counter was 1003
before one `lsusb -v -d 2516:0123` and 1005 afterward. The ring recorded ten
events; its retained `Q` then `E` pair contained setup bytes
`80 06 00 0a 00 00 04 00`: standard `GET_DESCRIPTOR`, descriptor type `0x0a`,
index zero, requested length four. The request was rejected and stalled by the
HAL. A following `GET_STATUS` completed normally. The eight-entry ring retained
only one of the two error events; the second request is not identified from
this dump, though the counter increased by two.

A separate `ck351_hid_control.py set 1 10 0 0` run left `dbg_setup_error` unchanged
at 1005 while the event index advanced from 65009 to 65128. Its retained trace
shows the Raw HID report-descriptor request for interface 1 and normal EP0
transfer completion. The Raw HID command did not cause the observed setup-error
increments. The RGB override remains active until the `resume` command; lock
indicators are not separately mapped to matrix LEDs in this firmware.

## ChibiOS IN-send timeout behavior

The current `tmk_core/protocol/chibios/usb_driver.c` retains the original
`continue` after a short or timed-out `obqWriteTimeout()`. That path marks a
zero-byte timeout, resets the output queue (discarding queued data), yields,
and retries writing the same report. Since the local timeout is not reduced
between retries, repeated timeouts can keep one `usb_endpoint_in_send()` call
waiting repeatedly. On a later send call, `endpoint->timed_out` changes a
finite timeout to `TIME_IMMEDIATE`.

A temporary experiment changed that `continue` to `return false`. It made one
send call stop after its first failed queue write, reporting failure and
dropping that report instead of retrying. It was reverted for the current A/B
build. The successful Raw HID stress run with `continue` demonstrates that the
normal send path works under that traffic; it does not prove that the timeout
branch was reached or compare both behaviors under actual queue exhaustion.
The IN-send timeout change is separate from the NUC121 EP0 dispatcher crash
fix.

## MBI scan timing instrumentation

`CK351_MBI_DEBUG` enables the volatile RAM structure `ck351_mbi_scan_stats` in
`mbi.c`. Each scan records its duration using GPT3's 1 MHz counter, so each
counter tick is one microsecond. The timer timeout flag records a scan that
reaches the next timer period. Average division is done in housekeeping, not
in the ISR. The structure is nine 32-bit words in this order:

1. `samples`
2. `last_duration_us`
3. `min_duration_us`
4. `max_duration_us`
5. `total_duration_us_low`
6. `total_duration_us_high`
7. `interval_overruns`
8. `pattern_loads`
9. `pattern_reuses`

The 64-bit total is represented as high/low words to avoid 64-bit arithmetic
in the Cortex-M0 interrupt. For an overrun, one interval is added to the
measured modulo duration; this assumes a scan cannot take multiple intervals.
Average duration is
`(high * 4294967296 + low) / samples`. `interval_overruns` increments when one
scan callback takes at least the configured timer interval. At startup, the
minimum is initialized to `UINT32_MAX`; read after at least one callback.

The NUC121 GPT is an up-counter. The elapsed-tick calculation was corrected
to use `end - start` normally and `interval - start + end` when the counter
wraps. All min/max/last/total/average duration readings and CPU-load estimates
collected before this correction are invalid and must be discarded. The
pattern load/reuse counters and GPT timeout-flag overrun count are independent
of that elapsed-time subtraction, but collect a fresh complete sample after
flashing the corrected build before drawing conclusions.

Earlier timing readings used `timer_read32()`, which has millisecond
resolution in this firmware. Those readings (including the old all-1-us
minimum/maximum and zero-overrun result) are invalid for evaluating the
microsecond scan interval and must not be used as timing evidence.

Read the structure from GDB while the target is halted:

```gdb
x/9wu &ck351_mbi_scan_stats
```

## MUX scan-order and pattern-reuse experiment

The scan order is currently `0, 1, 2, 3, 4, 5, 6, 7`, then repeats. This is
the ascending-order isolation run for checking whether faint light follows the
next MUX group. The current isolation
build shifts every MUX pattern normally; pattern reuse is disabled by default
so the reordered scan can be evaluated on its own. In this build,
`pattern_loads` counts full shifts and `pattern_reuses` should remain zero.

To test the latch-reuse experiment separately, temporarily add
`OPT_DEFS += -DCK351_MBI_PATTERN_REUSE` to `rules.mk`, rebuild and flash. The
driver then compares each 48-channel pattern against the pattern currently in
the MBI output latches and skips the serial shift only on an exact match. This
depends on the output latches retaining their values across MUX changes. Probe
slots 108-127 participate in pattern comparisons like other channels.

With a base pattern shared by MUX 4, 5, 6, 0 and 1 and distinct Caps, Num and
Scroll patterns in MUX 2, 3 and 7, expect four loads and four reuses per eight
scan ticks. If all MUX patterns are identical, expect one initial load followed
by reuse. In the current no-reuse isolation build, expect eight loads and zero
reuses per eight ticks.

After flash/reset, read the timing and pattern counters with
`x/9wu &ck351_mbi_scan_stats`. Confirm `last_scanned_mux` follows the stated
order (it is separately readable in the MBI globals), the counters match the
build mode and active color pattern, no incorrect/stale colors appear, and
`interval_overruns` remains zero. Test solid white, independently colored
status LEDs, per-key patterns, and Raw HID probe slots before enabling reuse.
The current standard CK351 isolation build is 30,180 bytes of Flash. The
pattern-reuse option is not enabled in that image.

For timing comparisons, compare fresh runs with `MBI_SCAN_TIMER_INTERVAL` set
to 1000 us and 833 us. After each flash/reset, run the same USB/typing workload
for the same duration, then halt and capture all nine words. Check that `samples`
continues increasing, `interval_overruns` stays zero, and USB/Raw HID behavior
remains correct. Compare min, max and calculated average across runs. This
instrumentation's nine-word stats structure occupies 36 bytes; the standard
CK351 image with the MUX reuse experiment is 30,312 bytes of Flash. The RTT
image size has not been remeasured after this change.

First valid idle sample at a 1000 us interval: `samples=5275`, last 413 us,
minimum 406 us, maximum 442 us, total 2,161,955 us, calculated average
409.8493 us, and zero interval overruns. The observed idle maximum is 44.2% of
the 1000 us interval and 53.1% of an 833 us interval (391 us margin). This
suggests 833 us is plausible, but it is only an idle baseline; repeat with USB
traffic and concurrent typing before adopting the faster scan interval.

In the user's comparison, the Raw HID command loop produced no visible
flicker at 1000 us but slight visible flicker at 833 us. Thus device open/close
churn alone does not explain the flicker; the faster scan interval or its
interaction with USB activity is implicated. The 833 us timing statistics had
zero callback overruns, so callback execution time alone does not explain it;
the current statistics do not measure interrupt-entry jitter or MUX dwell-time
variation.

With `MBI_SCAN_TIMER_INTERVAL=833` and the original `continue` behavior
restored in `usb_endpoint_in_send()`, the user ran the Raw HID command loop
while measuring: `samples=61346`, last 241 us, minimum 238 us, maximum 277 us,
total 14,882,362 us, average 242.6 us, and zero interval overruns. This is
about 29.1% average scan time and 33.3% at the observed maximum relative to the
833 us interval. Slight visible flicker was reported during this Raw HID
stress loop, but not during normal use. The selected interval remains 833 us;
the stress-only flicker is a known tradeoff, not evidence of missed scan
periods. Use 1000 us instead if eliminating that visible flicker under this
unusual sustained Raw HID workload is preferred over the higher refresh rate.

## Preserved switches

- `CK351_USB_DEBUG`: enabled in `rules.mk`. Keeps counters, eight-entry ring,
  first-guard snapshot, freeze flag and hardware-breakpoint marker. No RTT needed.
- `CK351_USB_LEGACY_EP0_CLEANUP`: undefined. Enables the preserved old EP0
  pointer/count resets after the OUT callback. Disabled because the callback
  may already have started the next transfer in the shared IN/OUT state.
- `CK351_USB_LEGACY_SETUP_ERROR_CLEANUP`: undefined. Enables the preserved
  experimental pointer/count resets before the common HAL `setup_error()`
  stall handling. Standard stalls, transfer flags and error state handling
  remain active, as do the setup-error counter and event logging.
- SRAM guard recovery remains active and unchanged.

The dispatcher fix is independent of these switches. The current comparison
build disables the experimental post-callback and `setup_error()` resets while
retaining both code blocks behind their legacy macros. The reported tests show
no guard hit with the cleanup disabled. Keyboard lock indicators have no
separate matrix-LED mapping in this firmware, so they are not a validation
criterion.

## Test the cleanup step

Build with the QMK toolchain and flash. Load the ELF from that exact build.
For JLinkGDBServer on port 2331, use:

```gdb
target remote localhost:2331
monitor halt
symbol-file /home/ax/projekte/nuc123/qmk_firmware/.build/ck351___default.elf
delete breakpoints
monitor reset
monitor halt
hbreak *ck351_usb_debug_guard_hit
continue
```

Run the reproduction while typing:

```sh
for iteration in $(seq 1 500); do
    lsusb -v -d 2516:0123 > /dev/null
    /home/ax/projekte/nuc123/tools/ck351_hid_control.py set 1 10 0 0
done
```

After completion, interrupt GDB and check:

```gdb
p/u *(unsigned int *)&dbg_guard_ep0
p/u *(unsigned int *)&ck351_usb_debug_frozen
p/u *(unsigned int *)&ck351_usb_debug_next
p/u *(unsigned int *)&dbg_setup_error
```

Expect guard and frozen zero, event count increasing, and successful Raw HID
responses and keyboard inputs. Also check keyboard LEDs and USB reconnection.
A clean guard count alone does not demonstrate control-transfer correctness.
Compare `dbg_setup_error` before and after the test. An increase can be an
expected stall for an unsupported control request, not necessarily a failure.
The observed type-`0x0a` descriptor request from `lsusb` is such a candidate.
The counter did not increase during the isolated Raw HID command.

If the breakpoint triggers, stop the host loop and leave the target halted:

```gdb
p/u *(unsigned int *)&ck351_usb_debug_next
x/8wx &ck351_usb_debug_guard
x/48wx &ck351_usb_debug_log
```

Snapshot words: ISR entry INTSTS, INTSTS at guard, SETUP processed, OUT hardware
slot, MXPLD, EP0 state, receiving, transmitting. The marker is reached before
the guard counter increments; the ring is already frozen.
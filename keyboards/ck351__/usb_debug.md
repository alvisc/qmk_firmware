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

A separate `ck351_rgb.py set 1 10 0 0` run left `dbg_setup_error` unchanged
at 1005 while the event index advanced from 65009 to 65128. Its retained trace
shows the Raw HID report-descriptor request for interface 1 and normal EP0
transfer completion. The Raw HID command did not cause the observed setup-error
increments. The RGB override remains active until the `resume` command; lock
indicators are not separately mapped to matrix LEDs in this firmware.

## MBI scan timing instrumentation

`CK351_MBI_DEBUG` enables the volatile RAM structure `ck351_mbi_scan_stats` in
`mbi.c`. Each scan records its duration using GPT3's 1 MHz counter, so each
counter tick is one microsecond. The timer timeout flag records a scan that
reaches the next timer period. Average division is done in housekeeping, not
in the ISR. The structure is seven 32-bit words in this order:

1. `samples`
2. `last_duration_us`
3. `min_duration_us`
4. `max_duration_us`
5. `total_duration_us_low`
6. `total_duration_us_high`
7. `interval_overruns`

The 64-bit total is represented as high/low words to avoid 64-bit arithmetic
in the Cortex-M0 interrupt. For an overrun, one interval is added to the
measured modulo duration; this assumes a scan cannot take multiple intervals.
Average duration is
`(high * 4294967296 + low) / samples`. `interval_overruns` increments when one
scan callback takes at least the configured timer interval. At startup, the
minimum is initialized to `UINT32_MAX`; read after at least one callback.

Earlier timing readings used `timer_read32()`, which has millisecond
resolution in this firmware. Those readings (including the old all-1-us
minimum/maximum and zero-overrun result) are invalid for evaluating the
microsecond scan interval and must not be used as timing evidence.

Read the structure from GDB while the target is halted:

```gdb
x/7wu &ck351_mbi_scan_stats
```

Compare at least two fresh runs with `MBI_SCAN_TIMER_INTERVAL` set to 1000 us
and 833 us. After each flash/reset, run the same USB/typing workload for the
same duration, then halt and capture all seven words. Check that `samples`
continues increasing, `interval_overruns` stays zero, and USB/Raw HID behavior
remains correct. Compare min, max and calculated average across runs. This
instrumentation adds only 28 bytes of state; the corrected standard CK351 build
is 30,044 bytes of Flash. With RTT enabled, the image is 32,228 bytes.

First valid idle sample at a 1000 us interval: `samples=5275`, last 413 us,
minimum 406 us, maximum 442 us, total 2,161,955 us, calculated average
409.8493 us, and zero interval overruns. The observed idle maximum is 44.2% of
the 1000 us interval and 53.1% of an 833 us interval (391 us margin). This
suggests 833 us is plausible, but it is only an idle baseline; repeat with USB
traffic and concurrent typing before adopting the faster scan interval.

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
    /home/ax/projekte/nuc123/tools/ck351_rgb.py set 1 10 0 0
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
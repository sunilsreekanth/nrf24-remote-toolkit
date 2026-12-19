# Raw capture format

`firmware/raw_sniffer` writes plain text to its USB serial port at **921600
baud, 8N1**. It does not write to flash or to an SD card; capturing to a file
is the job of your serial terminal or logging script.

## Line types

At boot the sketch prints a banner, the output of `radio.printDetails()` and
`ready`. Those are useful for confirming the radio communication, but are not
packet records.

Each received FIFO read is printed on its own line:

```text
PKT t=12345 ch=30 p=1 <64 uppercase hex characters>
```

The fields are:

| Field | Meaning |
|---|---|
| `t=...` | ESP32 `millis()` timestamp in milliseconds when the read was printed. It is a device uptime counter, not a wall-clock time, and restarts when the board resets. |
| `ch=...` | nRF24 channel currently selected by the sniffer: 3, 30 or 80. Centre frequency in MHz is 2400 + channel, giving 2403, 2430 and 2480 MHz. |
| `p=...` | nRF24 data pipe that reported the read. With this sketch's configuration, pipes 0, 1 and 2 are open for alternating preamble patterns and pipes 3-5 are closed. |
| final token | Exactly 64 hex characters representing the 32 bytes in the FIFO as read by `radio.read()`. |

The firmware also prints periodic progress lines:

```text
# cycle 8 pkts=42 p0=0 p1=19 p2=23 p3=0 p4=0 p5=0
```

The cycle counter and per-pipe counters are diagnostic only. Any line not
beginning with `PKT ` is ignored by the bundled Python inspection tool.

The hex values in this document are field placeholders, not a captured frame.

## What the payload actually is

The nRF24 performs address matching in hardware. In this profile its
three-byte address is deliberately set to alternating bits (`0x555555` or
`0xAAAAAA`) so that it can lock onto the long alternating preamble sent by
PL1166/PL1167-family remotes. The radio then hands the FIFO contents to the
sketch. With CRC and dynamic payloads disabled, those bytes are the raw result
of that lock; they are not guaranteed to start at the remote's sync word or
to respect its byte boundaries.

The sniffer does not align bits, check CRC, deduplicate reads, identify a
button or validate that a payload came from a genuine remote. Two things
follow:

1. **Do not treat every read as a valid frame.** The air is noisy, the
   receiver is deliberately permissive and CRC is off. Repeated reads with a
   consistent pattern across more than one channel are more interesting than
   an isolated line.
2. **Compare at the bit level.** Byte-aligned hex comparisons can miss
   relationships when the address lock lands at different bit offsets inside
   the preamble. Expand each payload to 256 bits, most-significant bit first
   per byte, then look for shared runs and offsets between reads.

## Quick inspection with the bundled tool

`tools/inspect_capture.py` is a small standard-library-only summary utility:

```sh
python tools/inspect_capture.py path/to/capture.log
python tools/inspect_capture.py path/to/capture.log --gap-ms 250
```

It reports:

- valid `PKT` lines parsed, skipped malformed lines and time span;
- read counts per channel and per pipe;
- bursts separated by more than `--gap-ms` milliseconds (default 400);
- for each burst, its time span, channels, number of reads and the most
  common raw FIFO read.

That last field is literally the most frequent raw read. Because of possible
bit slips it is not necessarily a decoded frame. The tool does not infer
button identities or protocol semantics. It exits successfully if at least
one valid packet line was found in at least one input file.

## A sensible manual analysis routine

When starting with an unfamiliar but compatible remote:

1. Record a quiet baseline with no remote button pressed. Note whether the
   receiver produces background reads and what they look like.
2. Press one button once and capture the following burst. Repeat with pauses
   between presses so burst boundaries are clear in `t`.
3. Compare bursts for repeated button presses and for different buttons.
   Bits that stay constant may be preamble, sync or fixed fields; bits that
   change may encode command, device identity, state or a counter.
4. Check whether pressing the same button later produces a different frame.
   State-dependent, rolling or counter-based transmissions complicate simple
   replay. Some protocols need a sequence of frames rather than one.
5. Convert candidate patterns to a transmitted format only after checking
   how many leading bits the remote emits and how the transmitter must
   reproduce them. `firmware/frame_replayer` shows the specific 20-byte tail
   profile used by this starter.

Keep raw captures local. They can contain identifiers or codes unique to your
device and are intentionally ignored by this repository's `.gitignore`.

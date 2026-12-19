# ESP32 + nRF24L01+PA+LNA Remote-Control Sniffer & Replay Starter

A compact starting point for capturing raw 2.4 GHz remote-control packets with
an ESP32 and an nRF24L01+PA+LNA module, then using a captured frame as the
basis for a replay harness on a device you own or are authorized to test.

The included receiver is an experimental profile for **PL1166/PL1167-compatible
remotes using 1 Mbps GFSK** on nRF24 channels **3, 30 and 80**. It prints each
raw FIFO read over USB serial so you can analyze the traffic yourself.

> **Scope:** this is not a universal 2.4 GHz sniffer. It will not capture or
> decode Wi-Fi, Bluetooth, or every proprietary remote. An nRF24 is a packet
> radio with a fixed set of data rates and framing modes; the PA+LNA front-end
> extends the link budget but does not make the radio protocol-agnostic.
> No captured device codes or button maps are included.

## Repository layout

| Path | Purpose |
|---|---|
| [`firmware/raw_sniffer/`](firmware/raw_sniffer/) | Arduino sketch for ESP32 that listens with the PL1166/PL1167-oriented profile and streams raw packets to serial. |
| [`firmware/frame_replayer/`](firmware/frame_replayer/) | Generic serial-controlled transmitter starter. It sends a 20-byte frame tail you supply; there are no preloaded remote codes. |
| [`tools/inspect_capture.py`](tools/inspect_capture.py) | Small standard-library Python utility that counts packets and groups them into bursts. Descriptive only; it does not decode a protocol. |
| [`docs/wiring.md`](docs/wiring.md) | Hardware notes, pinout, power requirements and build toolchain. |
| [`docs/capture-format.md`](docs/capture-format.md) | Serial output format and how to read raw captures. |
| [`docs/adapting.md`](docs/adapting.md) | What the receiver profile assumes and how to approach another target. |

## Hardware

- ESP32 development board with an ESP-WROOM-32 module (the sketches were built
  with the `esp32:esp32:esp32` target).
- nRF24L01+PA+LNA module with an external 2.4 GHz SMA antenna.
- A stable **3.3 V** supply for the radio module. The prototype used modules
  with an 8-pin socket adapter carrying a 3.3 V regulator. Follow the power
  guidance in [`docs/wiring.md`](docs/wiring.md); never feed 5 V directly to
  the nRF24 module pins.
- Seven jumper wires: power, ground, CE, CSN, SCK, MOSI and MISO.
- A USB cable and computer for power, programming and serial capture.

Attach the antenna before powering the radio. Do not transmit without one.

## Wiring at a glance

| Connection | nRF24L01+PA+LNA pin | Notes |
|---|---|---|
| Regulated 3.3 V rail (not an ESP32 GPIO) | VCC | Supply rated for the PA+LNA module's current needs. See the power notes in the wiring guide. |
| Ground | GND | Common ground with the ESP32. |
| ESP32 GPIO4 (D4) | CE | `RF24 radio(4, 5);` |
| GPIO5 (D5) | CSN | SPI chip select and CE/CSN pair. |
| GPIO18 (D18) | SCK | Hardware VSPI clock. |
| GPIO23 (D23) | MOSI | Hardware VSPI MOSI. |
| GPIO19 (D19) | MISO | Hardware VSPI MISO. |
| Not connected | IRQ | The sketches poll the radio's status instead. |

The sketches call `SPI.begin(18, 19, 23, 5);` explicitly. If your ESP32 board
uses different GPIO routing, update both the `RF24 radio(ce, csn);` line and
the `SPI.begin(...)` call, then check the wiring guide for supply details.

## Build and flash

Install the Espressif ESP32 Arduino core and the **RF24** Arduino library
(TMRh20) through your IDE's library manager or `arduino-cli`. The export was
compile-checked with ESP32 Arduino core 4.0.0 and RF24 1.6.2.

With `arduino-cli` configured for your ESP32 core, the commands are:

```sh
arduino-cli compile --fqbn esp32:esp32:esp32 firmware/raw_sniffer
arduino-cli upload -p <PORT> --fqbn esp32:esp32:esp32 firmware/raw_sniffer
```

For the transmitter starter, use the same commands with
`firmware/frame_replayer` in place of `firmware/raw_sniffer`. The sketches use
different serial speeds, so check the section for the one you are using.

## Capturing raw packets

1. Wire the ESP32 and radio as above, connect the antenna, and check the supply
   voltage and current capability.
2. Compile and upload `firmware/raw_sniffer`. For a low-level check, open a
   serial monitor at **921600 baud, 8N1**. The sketch prints `ready` after its
   startup register dump.
3. Start your serial capture before operating the remote. Serial monitors that
   reset the board on open will reboot the ESP32; wait for `ready` again.
4. Hold the remote at close range and press one button at a time, recording
   the order and approximate timing. Bursts of identical or near-identical
   reads are a useful signal, but radio noise can also produce reads.
5. Save the serial text as a local capture file. Each received FIFO read looks
   like:

   ```text
   PKT t=12345 ch=30 p=1 <64 hex characters = the raw 32-byte FIFO read>
   ```

   The sketch prints every read; it has no repeat filter or built-in decoder.
6. Optionally get a quick overview of a local capture:

   ```sh
   python tools/inspect_capture.py path/to/capture.log
   ```

The printed payload is raw radio output, not a byte-aligned decoded frame. See
[`docs/capture-format.md`](docs/capture-format.md) for the fields, caveats and
an analysis approach.

## Replay starter

`firmware/frame_replayer` demonstrates how one working profile turns a frame
tail into over-the-air transmissions. It is **a transport example, not a
complete remote emulator**.

The working profile is aimed at remotes that send a long alternating preamble
before a sync marker. A captured frame in this layout looks like:

```text
AA AA AA AA D5 55 57 00 ... 80
\___ 4 bytes ___/\___ 20-byte "tail" ___/
```

The sketch configures the nRF24 address as `AA AA AA AA AA` and a fixed
32-byte payload. It fills the payload with 12 extra `AA` bytes followed by the
20-byte tail, reproducing the alternating preamble observed ahead of the `D5`
sync marker. The tail is transmitter input; it is not a supported remote code
by itself.

Upload `firmware/frame_replayer` and open the serial monitor at **115200 baud,
8N1**. It starts with:

```text
=== nRF24 remote-control frame replayer starter ===
radio.begin=OK chip=YES
...
SETTINGS copies=15 pa=1 pre=12 payload_bytes=32 tail_bytes=20 channels=3
```

Commands:

| Command | Meaning |
|---|---|
| `help` | Print command summary and a fabricated example. |
| `show` | Print current settings. |
| `copies=<1..100>` | Rounds to send; each round sends once on every configured channel. Default `15`. |
| `pa=<0..3>` | RF24 PA level: `0=MIN`, `1=LOW`, `2=HIGH`, `3=MAX`. Default `1`. |
| `pre=<0..12>` | Extra `AA` fill bytes placed before the tail in the fixed 32-byte payload. Default `12`. |
| `send <40 hex chars>` | Transmit the 20-byte tail you supply. Exactly 40 hex characters, no spaces inside the tail. |

The example below uses a **fabricated** tail. It is only there to show the
serial format and is not known to operate any device:

```text
send 00112233445566778899AABBCCDDEEFF00112233
```

Each `send` prints the settings and the requested tail, followed by a result:

```text
TX copies=15 pa=1 pre=12 channels=3 tail=00112233445566778899AABBCCDDEEFF00112233
SENT ok=45/45 tail=00112233445566778899AABBCCDDEEFF00112233
```

`ok` counts successful nRF24 `write()` calls; a successful call does not prove
the target device accepted or acted on the packet. With `copies=15` and three
channels the sketch attempts 45 transmissions per `send`. Higher PA and more
copies are not automatically better. Begin at low power with a nearby,
authorized target and a supply that can handle transmit current bursts.

To use a frame captured from a target that matches the profile, drop the
leading `AA AA AA AA` from the layout above and pass the remaining 20 bytes,
starting at `D5`, to `send`. Frames that are shorter, use another preamble or
sync pattern, or require acknowledgements will need changes to the sketch or
a different radio approach.

## Adapting it to your own target

The useful part of this repository is the pattern: tune the receiver to a
known signal of your own device, collect raw reads, compare them at the bit
level, then build the smallest transmitter that reproduces what worked.
[`docs/adapting.md`](docs/adapting.md) walks through the receiver assumptions,
the knobs available in these sketches and the limits of a raw replay starter.

## Limitations

- **Protocol scope.** The receiver profile targets PL1166/PL1167-compatible
  1 Mbps GFSK remotes with a matching long alternating preamble. It is not a
  spectrum analyzer or a generic demodulator. Other remotes using other
  chips, rates, framing, channels or preamble patterns may not be visible to
  it at all.
- **Raw reads are not decoded packets.** Because CRC is disabled, reads may be
  bit-shifted, partial, corrupted or noise. The sniffer deliberately prints
  them unfiltered.
- **Replay is not universal.** Many devices use rolling codes, challenge-response,
  encryption, acknowledgements or state-dependent frames. This starter does
  not defeat or implement any of those; it only transmits bytes you give it.
- **Hardware variability.** PA+LNA modules, power adapters, antennas, boards
  and local RF conditions vary. The nRF24 is a 3.3 V device with strict supply
  needs; poor power delivery is a common cause of confusing behavior.
- **Quality status.** This is an experimental starter, not a certified or
  guaranteed tool. The export is compile-checked, but you are responsible for
  validating behavior on your own hardware and target.

## Responsible use

Use radio reception and transmission only on devices you own or have explicit
permission to test, and follow the radio regulations that apply where you
operate. Captured frames, device identifiers and raw logs can be sensitive:
keep them out of public repositories and rotate any credentials that have
ever appeared in shared files. The `.gitignore` here is a convenience, not a
security boundary.

## License

[MIT](LICENSE).

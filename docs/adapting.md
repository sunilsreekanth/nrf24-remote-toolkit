# Adapting the starter to another target

This repository gives you a working receiver profile and a small transmitter
transport. It is a base for your own authorized experimentation, not a
universal remote control library. This page explains the assumptions so you
can decide what has to change for a different device.

## 1. Start with authorization and the right expectations

Only test devices you own or have explicit permission to test. Radio
transmission is regulated and rules differ by location and frequency.

Then identify what kind of link the target uses. A remote that is described
only as "2.4 GHz" could use Wi-Fi, Bluetooth Low Energy, Zigbee, a proprietary
FSK or GFSK scheme, or something else. An nRF24L01 is not a software-defined
radio: it handles its own supported GFSK packet formats and cannot be
retuned in firmware to demodulate arbitrary signals. The current profile is
specifically aimed at PL1166/PL1167-family remotes at 1 Mbps.

## 2. Understand the provided receiver profile

`firmware/raw_sniffer/raw_sniffer.ino` configures the nRF24 as follows:

| Setting | Value | Reason |
|---|---|---|
| Data rate | 1 Mbps | Matches the PL1166/PL1167-family rate used by this profile. |
| CRC | Disabled | Receive the raw FIFO contents without requiring an nRF24-format CRC. |
| Auto-acknowledgement | Disabled | This is a receive-only observation mode, not an nRF24 acknowledged link. |
| Dynamic payloads | Disabled | Fixed 32-byte FIFO reads. |
| Payload size | 32 bytes | Captures a fixed window of received bits from the address match onward. |
| Address width | 3 bytes | The alternating preamble itself is used as the address. |
| Open reading pipes | 0: `0x555555`, 1: `0x55AAAA` base, 2: `0xAAAAAA` | Covers both alternating preamble polarities. Pipes 3-5 are closed. |
| Channels | 3, 30, 80 | 2403, 2430 and 2480 MHz, the three channels used by the remote family in this profile. |
| Dwell | 20 ms per channel | Long enough to catch a burst on one channel before hopping. |

The firmware prints whatever the radio delivers. It has no decoder. The fact
that the radio accepts a read does not by itself prove the bits came from a
valid remote transmission.

### If your remote is in the same family

It may be visible immediately, or it may use different channels or timing.
Try:

1. **Confirm the family and modulation first.** Another PL1166/PL1167-based
   remote is a better candidate than an unrelated 2.4 GHz gadget. Look for
   regulatory filings, markings on the remote's radio IC or published
   reverse-engineering material for your own device.
2. **Capture close to the target.** Start with the remote approximately
   0.3-0.5 m from the antenna, with clear line of sight and the antenna
   attached. Reduce distance before changing code. Avoid touching or
   grounding the antenna.
3. **Check your supply.** Weak or noisy 3.3 V supply, long jumper wires and a
   missing antenna are common sources of confusing behavior. The PA+LNA
   module's amplifier does not compensate for a bad supply.
4. **Vary the channel list.** Edit `CHANNELS[]` in the sniffer. A 2.4 GHz
   ISM-band device often uses a few channels spread across the band. An
   nRF24 channel `c` is centred at 2400 + `c` MHz. A blind pass across all
   channels from 2 to 80 is slow with a 20 ms dwell and is not a substitute
   for knowing the likely frequencies. Keeping a few candidate channels
   gives each one more listening time per round.
5. **Vary dwell time.** Increase `DWELL_MS` if transmissions are very brief
   and missed between hops; decrease it if you need to cycle through more
   channels faster during a short burst. There is a tradeoff, and longer
   dwell does not cover simultaneous channels.
6. **Leave the raw settings alone initially.** Changing multiple radio
   parameters at once makes it hard to tell what helped. First confirm that
   reads appear in time with button presses.

### If your remote is from another family

The alternating-preamble trick may not apply. Some packet radios expose a
promiscuous mode or fixed-address receive mode that suits their own format.
Others require a different transceiver entirely. The nRF24 has only its own
hardware modem; check whether its supported data rates, deviation and frame
synchronisation can match the target at all before assuming a code change is
enough. A logic analyzer on the remote's radio bus or a suitable SDR can be
more informative, but are outside the scope of this starter.

## 3. Make captures interpretable

A productive first session looks like this:

1. Observe a quiet baseline with no button pressed.
2. Press one button a few times with clear pauses and record the order.
3. Capture a second session pressing different buttons.
4. Inspect bursts with `python tools/inspect_capture.py capture.log`.
5. Work with the raw 32-byte hex payloads at bit level. The sniffer's read
   can start at different bit offsets inside the alternating preamble, so
   compare bits and search for shared patterns at multiple offsets.
6. Look for a short recurring marker or sync region and for fields that vary
   with each command. All repeated reads from a single press are not
   necessarily identical, and reads from a single burst can include noise.

Keep your notes and raw captures local. Do not publish your actual remote's
codes or captures unless you have deliberately sanitized them and intend to
share that data.

## 4. Turn an observation into a transmit experiment

The provided `frame_replayer` is deliberately generic. Its serial command only
takes bytes; it has no concept of a button, a device state or a captured
frame table. Those choices belong to whatever application you build for your
authorized target.

The starter's default transmit layout is:

```text
Captured layout:   AA AA AA AA | D5 55 57 00 ... 80
                   four AA     20-byte tail beginning at the sync marker
Serial input:      only the 20-byte tail (40 hex characters)
nRF24 TX address:  AA AA AA AA AA
Payload (32 B):    AA repeated pre times | 20-byte tail | zero padding if any
Channels:          3, 30, 80, interleaved every round
```

The leading `AA` bytes matter: in the profile used by the prototype, the
nRF24's own short preamble plus the all-`AA` address and extra payload fill
reproduced enough of the remote's long alternating preamble to be acted on.
Simply sending the changing data bytes as a normal nRF24 packet was not the
same waveform.

Useful things to vary in `firmware/frame_replayer/frame_replayer.ino` once you
understand your target:

- `CHANNELS[]`: transmit on the frequencies the target listens on.
- `TX_ADDR`, `PREAMBLE_FILL`, `TAIL_LEN`, `PAYLOAD_LEN`, data rate, CRC and
  address width: these define the transmitted waveform profile. Changing
  them changes the meaning of the serial tail; keep notes on the format.
- `copies` at runtime: each press by a real remote may send many copies in a
  burst. Start small and observe; more is not always better.
- `pa` at runtime: 0 is minimum and 3 is maximum in the RF24 API. Use only
  enough for a nearby authorized test. Higher settings draw more current and
  can overload a weak supply.
- `pre` at runtime: number of preamble-fill bytes placed in the fixed payload
  before the tail. The working prototype used 12; other protocols may need a
  different length or no such construction.

Important limits:

- **No feedback from the target is built in.** `SENT ok=...` means only that
  the nRF24 accepted a transmit request. The target may ignore it.
- **State matters.** A remote may transmit a snapshot of its settings or a
  different frame depending on what it last did. Sending one repeated frame
  may produce only one kind of behavior or none. You must model any
  state-dependent frames yourself.
- **Replay is not always possible.** Rolling codes, counters checked by the
  receiver, cryptographic authentication, pairing and bidirectional
  challenge-response are designed to prevent simple replay. This starter
  does not bypass them. Respect those boundaries.
- **Timing matters.** Some appliances require gaps between frames or a
  particular multi-frame sequence. Observe timing before adding complexity.

## 5. Keep the public starter clean

This export intentionally contains only generic starter code. If you fork or
extend it:

- keep raw captures, precomputed frame tables, device names, identifiers and
  local credentials out of the repository;
- rewrite or remove device-specific command names before sharing;
- check every file that will be tracked, not only the files you remember
  editing;
- remember that deleting a file in a later commit does not remove it from
  earlier history. Start a fresh history if sensitive material was ever
  committed.

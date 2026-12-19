# Hardware, wiring and power

The two sketches share the same hardware profile: an ESP32 development board
connected over SPI to an nRF24L01+PA+LNA module with an SMA antenna.

## Bill of materials

| Item | Notes |
|---|---|
| ESP32 development board | An ESP-WROOM-32 dev board was used with the Arduino target `esp32:esp32:esp32`. GPIO numbers, not silkscreen aliases, matter in the code. |
| nRF24L01+PA+LNA module | 2.4 GHz packet radio with a power amplifier and low-noise amplifier. The PA+LNA variant is more demanding on the supply than a bare nRF24L01+ module. |
| Regulated 3.3 V supply for the radio | The prototype used modules with an 8-pin socket adapter containing a 3.3 V regulator, fed from a 5 V USB/VIN rail. See the warning below before copying that approach. |
| 2.4 GHz SMA antenna | Fit it before applying power. Never transmit without an antenna attached. |
| Female-female jumper wires | Seven connections: VCC, GND, CE, CSN, SCK, MOSI, MISO. |
| USB cable and host computer | For power, programming and a serial terminal. |

## Important power guidance

The nRF24L01 radio is a **3.3 V device**. Its supply pins are not 5 V tolerant.
Never connect 5 V directly to the module's VCC or signal pins.

The PA+LNA module also draws substantially more current than a plain nRF24
during transmit bursts. An ESP32's built-in 3.3 V regulator is not a reliable
supply for it, and long thin jumper wires can cause enough voltage droop to
make the radio reset or behave unpredictably.

The hardware-tested arrangement used here was:

- the module seated in its supplied 8-pin socket adapter, which carries a
  3.3 V regulator;
- only the adapter pins connected to the ESP32;
- adapter VCC fed from the ESP32 board's 5 V USB/VIN rail and adapter GND to
  ESP32 GND;
- **not** feeding the adapter from the ESP32's 3.3 V pin.

That arrangement worked with the specific adapter and board used to develop
the prototype; it is not a guarantee for every third-party adapter. Before
powering, verify what your board's VIN pin actually supplies and what your
adapter expects. Confirm the voltage reaching the module is about 3.3 V and
if necessary measure it under load. Use a dedicated, well-decoupled 3.3 V
regulator rated for peak transmit current if your adapter is not suitable or
is unknown. Do not power an unfitted module at 5 V to "test" it.

Checklist:

1. Antenna attached before power is applied.
2. No direct 5 V connection to any nRF24 module pin.
3. Common ground between ESP32 and radio supply.
4. Regulated voltage at the module is confirmed as approximately 3.3 V and
   stable during transmit bursts.
5. Only ESP32 GPIOs the nRF24 can tolerate at 3.3 V logic are connected to CE,
   CSN, SCK, MOSI and MISO. The ESP32's GPIO outputs are 3.3 V logic.

## Pin mapping

Both sketches use these GPIO numbers:

| ESP32 GPIO | Board label commonly used | Direction | nRF24 pin | Purpose |
|---|---|---|---|---|
| GPIO4 | D4 | Output to radio | CE | Chip enable / TX or RX mode control. |
| GPIO5 | D5 | Output to radio | CSN | SPI chip select. |
| GPIO18 | D18 | Output to radio | SCK | VSPI clock. |
| GPIO23 | D23 | Output to radio | MOSI | VSPI master-out, slave-in. |
| GPIO19 | D19 | Input from radio | MISO | VSPI master-in, slave-out. |
| Not connected | - | - | IRQ | The sketches poll the radio instead. |

The supply connections are VCC to the regulated 3.3 V rail and GND to common
ground; they are intentionally not shown as ESP32 GPIO connections.

Code:

```cpp
RF24 radio(4, 5);            // CE = GPIO4, CSN = GPIO5
SPI.begin(18, 19, 23, 5);    // SCK, MISO, MOSI, SS
```

Most ESP32 Arduino board variants use these as their default VSPI pins. If
you adapt the code to a different board or pinout, change both the `RF24`
construction and `SPI.begin(...)` arguments to match your wiring.

## Toolchain

In the Arduino IDE, install the Espressif ESP32 core and the RF24 library by
TMRh20. Select your ESP32 board and upload each sketch from its own folder.

With `arduino-cli`:

```sh
arduino-cli compile --fqbn esp32:esp32:esp32 firmware/raw_sniffer
arduino-cli upload -p <PORT> --fqbn esp32:esp32:esp32 firmware/raw_sniffer
```

Replace the sketch folder with `firmware/frame_replayer` for the transmitter
starter.

The export was compile-checked here with:

- `arduino-cli` 1.6.0
- ESP32 Arduino core 4.0.0
- RF24 library 1.6.2

Those versions are a record of what was tested, not a promise that only those
versions work. Newer or older library versions may require small API changes.

## Serial ports

The ESP32's USB-UART or native USB bridge appears as a COM port on Windows or
a `/dev/tty*` device on Linux/macOS. The port number can change when you
replug the board. Close any capture program before uploading.

- `raw_sniffer`: **921600 baud**, 8N1.
- `frame_replayer`: **115200 baud**, 8N1.

## If the radio is not detected

- Confirm the antenna is fitted and the module is fully seated.
- Recheck supply voltage, current capability, adapter seating and common ground.
- Confirm that CE/CSN/SCK/MOSI/MISO match the code's GPIO numbers.
- Confirm the RF24 library is installed and the board target is correct.
- Swap to a known-good short USB cable if programming is unreliable.

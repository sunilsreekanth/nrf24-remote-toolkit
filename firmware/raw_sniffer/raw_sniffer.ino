/*
 * Raw 2.4 GHz remote-control packet sniffer
 * Target hardware: ESP32 dev board + nRF24L01+PA+LNA (3.3 V supply, antenna fitted)
 *
 * This is an experimental receiver profile for PL1166/PL1167-compatible
 * remotes using 1 Mbps GFSK on nRF24 channels 3, 30 and 80
 * (2403, 2430 and 2480 MHz). It is not a universal 2.4 GHz sniffer.
 *
 * How the profile works
 * ---------------------
 * These remotes send a long alternating preamble before their sync word.
 * With CRC, auto-ack and dynamic payloads disabled, the nRF24 can use three
 * alternating address bytes to lock onto that preamble. The fixed-size FIFO
 * read is then printed as raw hex. Its bits may be shifted relative to the
 * remote's own byte boundaries, so decode at the bit level rather than
 * assuming the printed bytes are aligned frames.
 *
 * Both preamble polarities are covered by pipe 0 (0x555555) and pipe 2
 * (0xAAAAAA). Pipe 1's address shares its upper bytes with pipe 2, which is
 * how the nRF24 register layout supplies pipe 2's upper address bytes.
 *
 * Serial output (921600 baud, 8N1)
 * --------------------------------
 *   PKT t=<millis> ch=<channel> p=<pipe> <64 hex characters>
 *   # cycle <n> pkts=<total> p0=<n> ...
 *
 * Every FIFO read is printed; there is no repeat filter. The nRF24's startup
 * register dump is also printed. The firmware itself does not log to a file.
 *
 * Wiring used by this sketch
 * --------------------------
 *   CE=GPIO4, CSN=GPIO5, SCK=GPIO18, MOSI=GPIO23, MISO=GPIO19
 *   The radio module must be powered from a regulated 3.3 V source capable of
 *   supplying the PA+LNA module's current demands. See docs/wiring.md.
 */

#include <SPI.h>
#include <RF24.h>

RF24 radio(4, 5);

// Alternating-preamble receiver addresses.
static const uint8_t P0_ADDR[3] = {0x55, 0x55, 0x55};  // pipe 0: 0x555555
static const uint8_t P1_ADDR[3] = {0x55, 0xAA, 0xAA};  // upper bytes shared with pipe 2
static const uint8_t P2_ADDR[3] = {0xAA, 0xAA, 0xAA};  // pipe 2: 0xAAAAAA

// nRF24 channel = centre frequency in MHz - 2400.
const uint8_t CHANNELS[] = {3, 30, 80};  // 2403, 2430, 2480 MHz
const uint8_t NCH = sizeof(CHANNELS) / sizeof(CHANNELS[0]);
#define DWELL_MS 20
#define PAYLOAD_LEN 32

uint32_t totalPkts = 0;
uint16_t pipeHits[6] = {0, 0, 0, 0, 0, 0};
uint32_t cycleNo = 0;

void setup() {
  Serial.begin(921600);
  delay(300);
  Serial.println();
  Serial.println("=== nRF24 raw sniffer (1 Mbps, channels 3/30/80) ===");

  SPI.begin(18, 19, 23, 5);
  if (!radio.begin()) {
    Serial.println("ERROR: radio.begin() failed. Check power, wiring and chip.");
    while (true) {
      delay(1000);
    }
  }

  radio.setAutoAck(false);
  radio.setDataRate(RF24_1MBPS);
  radio.disableCRC();
  radio.disableDynamicPayloads();
  radio.setPayloadSize(PAYLOAD_LEN);
  radio.setAddressWidth(3);
  radio.openReadingPipe(0, P0_ADDR);
  radio.openReadingPipe(1, P1_ADDR);
  radio.openReadingPipe(2, P2_ADDR);
  radio.closeReadingPipe(3);
  radio.closeReadingPipe(4);
  radio.closeReadingPipe(5);
  radio.setChannel(CHANNELS[0]);
  radio.printDetails();
  radio.startListening();
  radio.flush_rx();
  Serial.println("ready");
}

void loop() {
  for (uint8_t c = 0; c < NCH; c++) {
    uint8_t ch = CHANNELS[c];
    radio.setChannel(ch);
    radio.flush_rx();
    delayMicroseconds(200);  // PLL settling
    uint32_t t0 = millis();
    while (millis() - t0 < DWELL_MS) {
      uint8_t pipe;
      if (radio.available(&pipe)) {
        uint8_t buf[PAYLOAD_LEN];
        radio.read(buf, PAYLOAD_LEN);
        totalPkts++;
        if (pipe < 6) pipeHits[pipe]++;
        Serial.printf("PKT t=%lu ch=%u p=%u ", (unsigned long)millis(), ch, pipe);
        for (uint8_t i = 0; i < PAYLOAD_LEN; i++) Serial.printf("%02X", buf[i]);
        Serial.println();
      }
    }
  }
  cycleNo++;
  if (cycleNo % 8 == 0) {
    Serial.printf("# cycle %lu pkts=%lu p0=%u p1=%u p2=%u p3=%u p4=%u p5=%u\n",
                  (unsigned long)cycleNo, (unsigned long)totalPkts,
                  pipeHits[0], pipeHits[1], pipeHits[2], pipeHits[3], pipeHits[4], pipeHits[5]);
  }
}

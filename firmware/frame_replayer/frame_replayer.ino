/*
 * Generic frame transmitter starter
 * Target hardware: ESP32 dev board + nRF24L01+PA+LNA (3.3 V supply, antenna fitted)
 *
 * This sketch sends a frame supplied over USB serial. It is a transport
 * example for building a replay tool for a device you own or are authorized
 * to test. No captured frames, device-specific commands or rolling-code
 * logic are included.
 *
 * Working transmit profile
 * ------------------------
 * The starter is configured for remotes that expect a long alternating
 * preamble before their frame. Bytes captured from such a remote were
 * observed in this layout:
 *
 *   AA AA AA AA D5 55 57 00 ... 80
 *   \___ 4 bytes ___/\___ 20-byte "tail" ___/
 *
 * The sketch's nRF24 address is AA AA AA AA AA. It fills a fixed 32-byte
 * payload with extra AA bytes (set by `pre`) followed by the 20-byte tail.
 * This reproduces the alternating preamble before the D5 sync marker.
 *
 * `send` therefore expects the tail only: exactly 40 hex characters for
 * 20 bytes. If you have a 24-byte capture matching the layout above, drop
 * the leading AA AA AA AA and send the remaining 20 bytes starting at D5.
 * The example tail in the help text is fabricated and is not a valid remote
 * code for any device.
 *
 * The tail is transmitted `copies` times on each channel, interleaved in
 * rounds across channels 3, 30 and 80. Defaults: copies=15, pa=1 (RF24_PA_LOW),
 * pre=12. Tune for your target and supply; more copies or higher PA are not
 * universally better.
 *
 * Serial console: 115200 baud, 8N1, one command per line.
 *   help | show
 *   send <40 hex characters>
 *   copies=<1..100> | pa=<0..3> | pre=<0..12>
 *
 * Wiring used by this sketch
 * --------------------------
 *   CE=GPIO4, CSN=GPIO5, SCK=GPIO18, MOSI=GPIO23, MISO=GPIO19
 *   Use a regulated 3.3 V supply suitable for the PA+LNA module and fit the
 *   antenna before powering. See docs/wiring.md.
 */

#include <SPI.h>
#include <RF24.h>
#include <stdlib.h>
#include <string.h>

RF24 radio(4, 5);

// ---- Transmit profile: adjust these for another target if needed ----------
static const uint8_t CHANNELS[] = {3, 30, 80};  // 2403, 2430, 2480 MHz
static const uint8_t NUM_CHANNELS = sizeof(CHANNELS) / sizeof(CHANNELS[0]);
static const uint8_t TX_ADDR[5] = {0xAA, 0xAA, 0xAA, 0xAA, 0xAA};
static const uint8_t PAYLOAD_LEN = 32;           // nRF24 fixed payload length
static const uint8_t TAIL_LEN = 20;              // bytes supplied after `send`
static const uint8_t PREAMBLE_FILL = 0xAA;       // repeated before the tail
static const uint8_t MAX_PRE = PAYLOAD_LEN - TAIL_LEN;
// ---------------------------------------------------------------------------

static uint8_t copies = 15;                      // rounds: 1 round = 1 TX per channel
static uint8_t paLevel = RF24_PA_LOW;
static uint8_t preBytes = MAX_PRE;
static char lineBuf[128];
static uint8_t lineLen = 0;

static void printSettings() {
  Serial.printf("SETTINGS copies=%u pa=%u pre=%u payload_bytes=%u tail_bytes=%u channels=%u\n",
                copies, paLevel, preBytes, PAYLOAD_LEN, TAIL_LEN, NUM_CHANNELS);
}

static void printTail(const uint8_t* tail) {
  for (uint8_t i = 0; i < TAIL_LEN; i++) Serial.printf("%02X", tail[i]);
}

static void printHelp() {
  Serial.println("Commands:");
  Serial.println("  send <40 hex chars>  transmit a 20-byte tail (one round per channel per copy)");
  Serial.println("  copies=<1..100>      rounds per send (default 15)");
  Serial.println("  pa=<0..3>            RF24 PA level, 0=MIN .. 3=MAX (default 1=LOW)");
  Serial.println("  pre=<0..12>          extra AA bytes before the tail (default 12)");
  Serial.println("  show                 print current settings");
  Serial.println("  help                 print this text");
  Serial.println("Example (fabricated tail, not a remote code):");
  Serial.println("  send 00112233445566778899AABBCCDDEEFF00112233");
}

static int hexNibble(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

static bool parseHex(const char* text, uint8_t* out, size_t n) {
  if (strlen(text) != n * 2) return false;
  for (size_t i = 0; i < n; i++) {
    int hi = hexNibble(text[i * 2]);
    int lo = hexNibble(text[i * 2 + 1]);
    if (hi < 0 || lo < 0) return false;
    out[i] = (uint8_t)((hi << 4) | lo);
  }
  return true;
}

// Transmit the same tail in repeated rounds, hopping across the channel list.
static void transmitTail(const uint8_t* tail) {
  uint8_t payload[PAYLOAD_LEN];
  memset(payload, 0, sizeof(payload));
  for (uint8_t i = 0; i < preBytes; i++) payload[i] = PREAMBLE_FILL;
  memcpy(payload + preBytes, tail, TAIL_LEN);

  uint16_t sent = 0;
  uint16_t attempts = 0;
  for (uint8_t k = 0; k < copies; k++) {
    for (uint8_t c = 0; c < NUM_CHANNELS; c++) {
      radio.setChannel(CHANNELS[c]);
      delayMicroseconds(250);  // channel settle
      attempts++;
      if (radio.write(payload, PAYLOAD_LEN)) sent++;
    }
  }
  radio.setChannel(CHANNELS[0]);

  Serial.printf("SENT ok=%u/%u tail=", sent, attempts);
  printTail(tail);
  Serial.println();
}

static bool parseSetting(const char* eq, long* value) {
  char* end = NULL;
  *value = strtol(eq + 1, &end, 10);
  return end != eq + 1 && end != NULL && *end == '\0';
}

static void processLine(char* line) {
  while (*line == ' ' || *line == '\t') line++;
  size_t n = strlen(line);
  while (n > 0 && (line[n - 1] == ' ' || line[n - 1] == '\t')) line[--n] = 0;
  for (size_t i = 0; i < n; i++) {
    if (line[i] >= 'A' && line[i] <= 'Z') line[i] = line[i] - 'A' + 'a';
  }
  if (n == 0) return;

  char* eq = strchr(line, '=');
  if (eq) {
    *eq = 0;
    long val = 0;
    if (!parseSetting(eq, &val)) {
      Serial.println("ERR value must be a whole number");
      return;
    }
    if (strcmp(line, "copies") == 0) {
      if (val >= 1 && val <= 100) {
        copies = (uint8_t)val;
        Serial.printf("OK copies=%u\n", copies);
      } else {
        Serial.println("ERR copies must be 1..100");
      }
      return;
    }
    if (strcmp(line, "pa") == 0) {
      if (val >= 0 && val <= 3) {
        paLevel = (uint8_t)val;
        radio.setPALevel(paLevel);
        Serial.printf("OK pa=%u\n", paLevel);
      } else {
        Serial.println("ERR pa must be 0..3");
      }
      return;
    }
    if (strcmp(line, "pre") == 0) {
      if (val >= 0 && val <= MAX_PRE) {
        preBytes = (uint8_t)val;
        Serial.printf("OK pre=%u\n", preBytes);
      } else {
        Serial.printf("ERR pre must be 0..%u\n", MAX_PRE);
      }
      return;
    }
    Serial.printf("ERR unknown setting '%s' (try 'help')\n", line);
    return;
  }

  if (strcmp(line, "help") == 0) {
    printHelp();
    return;
  }
  if (strcmp(line, "show") == 0) {
    printSettings();
    return;
  }
  if (strncmp(line, "send", 4) == 0 && (line[4] == ' ' || line[4] == '\t')) {
    char* arg = line + 4;
    while (*arg == ' ' || *arg == '\t') arg++;
    uint8_t tail[TAIL_LEN];
    if (!parseHex(arg, tail, TAIL_LEN)) {
      Serial.printf("ERR send expects exactly %u hex characters (%u-byte tail), with no spaces inside it\n",
                    TAIL_LEN * 2, TAIL_LEN);
      return;
    }
    Serial.printf("TX copies=%u pa=%u pre=%u channels=%u tail=", copies, paLevel, preBytes, NUM_CHANNELS);
    printTail(tail);
    Serial.println();
    transmitTail(tail);
    return;
  }

  Serial.printf("ERR unknown command '%s' (try 'help')\n", line);
}

void setup() {
  Serial.begin(115200);
  delay(300);
  SPI.begin(18, 19, 23, 5);
  bool ok = radio.begin();
  if (!ok) {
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
  radio.setAddressWidth(5);
  radio.setRetries(0, 0);
  radio.setPALevel(paLevel);
  radio.openWritingPipe(TX_ADDR);
  radio.stopListening();
  radio.setChannel(CHANNELS[0]);

  Serial.println();
  Serial.println("=== nRF24 remote-control frame replayer starter ===");
  Serial.printf("radio.begin=OK chip=%s\n", radio.isChipConnected() ? "YES" : "NO");
  Serial.println("Wiring: CE=GPIO4 CSN=GPIO5 SCK=GPIO18 MOSI=GPIO23 MISO=GPIO19");
  Serial.println("No captured codes are stored in this sketch. Type 'help' for commands.");
  printSettings();
}

void loop() {
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\r') continue;
    if (c == '\n') {
      lineBuf[lineLen] = 0;
      processLine(lineBuf);
      lineLen = 0;
    } else if (lineLen < sizeof(lineBuf) - 1) {
      lineBuf[lineLen++] = c;
    }
  }
}

#include <Wire.h>
#include <LiquidCrystal_I2C.h>

#define LDR_PIN 2          // LOW = light, HIGH = dark
#define LED_PIN 9          // mirrors what the LDR sees

const unsigned long UNIT = 150;   // ms per bit, MUST match the app
const byte MAX_LEN = 64;

LiquidCrystal_I2C lcd(0x27, 16, 2);

char message[MAX_LEN + 1];
byte msgLen = 0;
byte page = 0;
unsigned long lastPageTime = 0;

bool lightOn() {
  bool on = digitalRead(LDR_PIN) == LOW;
  digitalWrite(LED_PIN, on);
  return on;
}

void waitUntil(unsigned long start, unsigned long offset) {
  while (millis() - start < offset) lightOn();
}

// Byte format: 1 start bit (ON), 8 data bits (LSB first), 2 stop bits (OFF)
// Returns -1 on timeout or error
int readByte(unsigned long timeout) {
  unsigned long waitStart = millis();
  while (!lightOn()) {
    if (millis() - waitStart > timeout) return -1;
  }

  unsigned long t0 = millis();
  waitUntil(t0, UNIT / 2);
  if (!lightOn()) return -1;              // just a short glitch

  byte value = 0;
  for (byte i = 0; i < 8; i++) {
    // sample a bit late because an LDR is slow to see darkness
    waitUntil(t0, UNIT * (i + 1) + UNIT * 65 / 100);
    if (lightOn()) value |= (1 << i);
  }

  waitUntil(t0, UNIT * 965 / 100);        // inside the stop bits
  while (lightOn()) {
    if (millis() - t0 > UNIT * 14) return -1;   // light stuck on
  }
  return value;
}

void showStatus(const char* top, const char* bottom) {
  lcd.clear();
  lcd.print(top);
  lcd.setCursor(0, 1);
  lcd.print(bottom);
}

void showPage() {
  lcd.clear();
  for (byte i = 0; i < 32; i++) {
    byte index = page * 32 + i;
    if (index >= msgLen) break;
    lcd.setCursor(i % 16, i / 16);
    lcd.print(message[index]);
  }
}

void fail(const char* reason) {
  Serial.println(reason);
  showStatus("Error:", reason);
  msgLen = 0;
  // ignore the rest of the broken transmission
  unsigned long quiet = millis();
  while (millis() - quiet < UNIT * 15) {
    if (lightOn()) quiet = millis();
  }
}

// Frame: [length] [characters...] [checksum]
void receiveMessage() {
  int len = readByte(100);
  if (len < 1 || len > MAX_LEN) { fail("Bad start"); return; }

  msgLen = 0;
  showStatus("Receiving...", "");
  byte checksum = len;

  for (int i = 0; i < len; i++) {
    int c = readByte(UNIT * 15);
    if (c < 0) { fail("Signal lost"); return; }
    message[i] = c;
    checksum ^= c;
    Serial.print((char)c);
    lcd.setCursor(0, 1);
    lcd.print(i + 1);
    lcd.print("/");
    lcd.print(len);
  }
  Serial.println();

  int received = readByte(UNIT * 15);
  if (received != checksum) { fail("Data corrupted"); return; }

  message[len] = '\0';
  msgLen = len;
  page = 0;
  lastPageTime = millis();
  showPage();
}

void setup() {
  Serial.begin(9600);
  pinMode(LDR_PIN, INPUT_PULLUP);
  pinMode(LED_PIN, OUTPUT);
  lcd.init();
  lcd.backlight();
  showStatus("LiFi Receiver", "Waiting signal");
}

void loop() {
  if (lightOn()) receiveMessage();

  // long messages alternate between two screens
  if (msgLen > 32 && millis() - lastPageTime > 2500) {
    page = !page;
    lastPageTime = millis();
    showPage();
  }
}

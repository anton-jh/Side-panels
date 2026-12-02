// Moza pot test - Arduino Nano
//
// Wiring:
//  - 360-degree hall "potentiometer" (infinite rotation, analog output): supply to 5V and GND
//    (check its datasheet), signal to A1. Its output rises over one turn and then drops back
//    to the start (a sawtooth).
//  - Range pot (the old normal pot): outer legs to 5V and GND, wiper to A0.
//
// Sends one text line about every 5 ms (~200 Hz):  "<position> <range> <raw>"
//  - position: the hall knob's unwrapped angle, 16384 per turn. It keeps counting past the
//              wrap, so it can go to any number of turns in either direction (also negative).
//  - range:    range pot, 16 ADC reads summed (0..16368), lightly low-passed.
//  - raw:      the last plain hall reading (0..1023), only for setting HALL_MIN/HALL_MAX.
//
// Unwrapping: the hall output is read as fast as the ADC allows (~9 kHz). Between two reads
// the knob can only move a tiny bit, so the step to the new angle is always taken the short
// way around the circle: 1023 -> 0 is +1 count, not -1023. Readings that jump by more than
// MAX_JUMP in one step are thrown away. Those are the in-between values while the sensor's
// output swings from top to bottom at the wrap point.

const uint8_t HALL_PIN = A1;
const uint8_t RANGE_PIN = A0;

// Raw ADC values at the ends of the hall sensor's output swing. 0/1023 for a sensor that goes
// rail to rail. For a 0.5..4.5 V sensor it would be about 102/921: read the "Raw" value in
// the PC app while turning slowly across the wrap point to find yours.
const int HALL_MIN = 0;
const int HALL_MAX = 1023;

const int TURN = 1024;               // angle counts per turn (after mapping HALL_MIN..MAX)
const int MAX_JUMP = TURN / 32;      // bigger steps between two reads are glitches, not movement
const uint8_t RESYNC_AFTER = 50;     // ...unless they persist this many reads in a row (~6 ms)
const uint8_t OVERSAMPLE = 16;       // range pot: 16 x 10-bit reads -> 0..16368
const unsigned long HALL_WINDOW_US = 3000; // hall reading time per line, + ~2 ms range pot

long unwrapped = 0;                  // hall angle in counts, continuous
int lastAngle = 0;
int lastRaw = 0;
uint8_t rejected = 0;
float rangeFiltered = 0;

int readAngle() {
  lastRaw = analogRead(HALL_PIN);
  long a = (long)(lastRaw - HALL_MIN) * TURN / (HALL_MAX - HALL_MIN + 1);
  if (a < 0) a = 0;
  if (a > TURN - 1) a = TURN - 1;
  return (int)a;
}

void sampleHall() {
  int a = readAngle();
  int d = a - lastAngle;
  if (d > TURN / 2) d -= TURN;       // short way around the circle
  else if (d < -TURN / 2) d += TURN;
  if (abs(d) > MAX_JUMP && ++rejected < RESYNC_AFTER) return;
  rejected = 0;
  lastAngle = a;
  unwrapped += d;
}

uint16_t readRange() {
  uint16_t sum = 0;
  for (uint8_t i = 0; i < OVERSAMPLE; i++) sum += analogRead(RANGE_PIN);
  return sum;
}

void setup() {
  Serial.begin(115200);
  analogRead(HALL_PIN);              // first read after power-up can be off
  lastAngle = readAngle();
  rangeFiltered = readRange();
}

void loop() {
  // Average the unwrapped hall angle over the window (relative to its start, so the sum
  // stays small however many turns the knob has done).
  unsigned long start = micros();
  long base = unwrapped;
  long sumRel = 0;
  long n = 0;
  while (micros() - start < HALL_WINDOW_US) {
    sampleHall();
    sumRel += unwrapped - base;
    n++;
  }
  long position = base * 16 + (sumRel * 16) / n; // 16 x 1024 = 16384 per turn

  rangeFiltered += (readRange() - rangeFiltered) * 0.3f;  // simple low-pass against jitter

  Serial.print(position);
  Serial.print(' ');
  Serial.print((long)(rangeFiltered + 0.5f));
  Serial.print(' ');
  Serial.println(lastRaw);
}

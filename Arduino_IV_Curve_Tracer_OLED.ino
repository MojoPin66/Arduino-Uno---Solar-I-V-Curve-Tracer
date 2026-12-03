// Solar PV I-V Curve Tracer
// A0: panel voltage
// A1: current (AD620)
// D9: PWM -> MOSFET gate
// A4: OLED SDA
// A5: OLED SCL (SCK/SDK)

#include <Wire.h>
#include <U8g2lib.h>

U8G2_SSD1306_128X64_NONAME_1_HW_I2C u8g2(U8G2_R0, /* reset=*/ U8X8_PIN_NONE);

// Constants
const uint8_t PWM_PIN = 9;
const float VREF = 5.0;
const float K_V = 2.00;
const float K_I = 0.0626;
const float V_OFF = 0.0;
const float I_OFF = 0.0;

// Sweep Settings
const uint8_t N_AVG = 16;
const uint8_t PWM_STEP = 5;
const uint16_t SETTLE_MS = 150;
const unsigned long SWEEP_PERIOD_MS = 30000UL;

// Plot Scale
const float V_AXIS_MAX = 8.0;
const float I_AXIS_MAX = 0.25;
const float IDEAL_VOC = 7.2;
const float IDEAL_ISC = 0.21;

const uint8_t PLOT_X0 = 18;
const uint8_t PLOT_Y0 = 46;
const uint8_t PLOT_W = 106;
const uint8_t PLOT_H = 36;

// Array holding all points
const uint8_t MAX_PTS = 255/PWM_STEP + 1;
uint8_t ptX[MAX_PTS];
uint8_t ptY[MAX_PTS];
uint8_t ptCount = 0;

float maxVoltage = 0.0;
float maxCurrent = 0.0;
float maxPower = 0.0;
uint16_t sweepCount = 0;

uint8_t mapV(float v) {
  return PLOT_X0 + (uint8_t)((constrain(v, 0.0, V_AXIS_MAX) / V_AXIS_MAX) * PLOT_W);
}

uint8_t mapI(float i) {
  return PLOT_Y0 - (uint8_t)((constrain(i, 0.0, I_AXIS_MAX) / I_AXIS_MAX) * PLOT_H);
}

float readVolts(uint8_t pin) {
  uint16_t sum = 0;
  for (uint8_t i = 0; i < N_AVG; i++) sum += analogRead(pin);
  return (sum / (float)N_AVG) * VREF / 1023.0;
}

void measurePoint(uint8_t pwm) {
  analogWrite(PWM_PIN, pwm);
  delay(SETTLE_MS);

  float V = readVolts(A0) * K_V + V_OFF;
  float I = readVolts(A1) * K_I + I_OFF;
  if (V < 0) V = 0;
  if (I < 0) I = 0;
  float P = V * I;

  // peak voltage, peak current, and peak power during sweep
  if (V > maxVoltage) maxVoltage = V;
  if (I > maxCurrent) maxCurrent = I;
  if (P > maxPower) maxPower = P;

  Serial.print(pwm); Serial.print(',');
  Serial.print(V, 3); Serial.print(',');
  Serial.print(I, 4); Serial.print(',');
  Serial.println(P, 3);

  if (ptCount < MAX_PTS) {
    ptX[ptCount] = mapV(V);
    ptY[ptCount] = mapI(I);
    ptCount++;
  }
}

void renderOLED() 
{
  u8g2.firstPage();
  do {
    u8g2.setFont(u8g2_font_5x7_tr);

    // Measured Values per Sweep
    u8g2.setCursor(0, 7);
    u8g2.print(F("Sweep #"));
    u8g2.print(sweepCount);
    u8g2.setCursor(68, 7);
    u8g2.print(F("Pmax:"));
    u8g2.print(maxPower, 2);
    u8g2.print(F("W"));

    // Axis Labels
    u8g2.setCursor(0, 16); u8g2.print(F(".25"));
    u8g2.setCursor(4, 46); u8g2.print(F("0A"));
    u8g2.setCursor(114, 54); u8g2.print(F("8V"));

    // Axes Lines
    u8g2.drawVLine(PLOT_X0, 10, PLOT_H + 1);
    u8g2.drawHLine(PLOT_X0, PLOT_Y0, PLOT_W + 1);

    // Ideal Curve
    uint8_t lastX = 0, lastY = 0;
    for (uint8_t s = 0; s <= 24; s++) {
      float v = (IDEAL_VOC * s) / 24.0;
      float i = IDEAL_ISC * (1.0 - exp((v - IDEAL_VOC) / 0.55));
      if (i < 0) i = 0;
      uint8_t x = mapV(v);
      uint8_t y = mapI(i);
      if (s > 0 && (s % 2 == 0)) {
        u8g2.drawLine(lastX, lastY, x, y);
      }
      lastX = x;
      lastY = y;
    }

    // Measured I-V Curve (Solid + Dots)
    for (uint8_t j = 0; j < ptCount; j++) {
      u8g2.drawDisc(ptX[j], ptY[j], 1);
      if (j > 0) {
        u8g2.drawLine(ptX[j - 1], ptY[j - 1], ptX[j], ptY[j]);
      }
    }

    // Display Peak Voltage (Voc) and Peak Current (Isc) on the bottom row
    u8g2.setCursor(0, 63);
    u8g2.print(F("Voc:"));
    u8g2.print(maxVoltage, 2);
    u8g2.print(F("V  Isc:"));
    u8g2.print(maxCurrent, 3);
    u8g2.print(F("A"));

  } while (u8g2.nextPage());
}

void runSweep() {
  sweepCount++;
  ptCount = 0;

  // Reset peak values after starting each sweep
  maxVoltage = 0.0;
  maxCurrent = 0.0;
  maxPower = 0.0;

  Serial.print(F("--- Sweep #"));
  Serial.print(sweepCount);
  Serial.println(F(" ---"));
  Serial.println(F("PWM,V,I,P"));

  for (int pwm = 0; pwm <= 255; pwm += PWM_STEP) {
    measurePoint((uint8_t)pwm);
  }

  analogWrite(PWM_PIN, 0); // Freezes Arduino if MOSFET and OLED are running simultaneously
  delay(20);

// Print important values noted above
  Serial.print(F("Voc (Peak Voltage): ")); Serial.print(maxVoltage, 3); Serial.println(F(" V"));
  Serial.print(F("Isc (Peak Current): ")); Serial.print(maxCurrent, 4); Serial.println(F(" A"));
  Serial.print(F("Pmax (Peak Power) : ")); Serial.print(maxPower, 3);   Serial.println(F(" W\n"));

  renderOLED();
}

void setup() {
  pinMode(PWM_PIN, OUTPUT);
  analogWrite(PWM_PIN, 0);

  Serial.begin(9600);
  u8g2.begin();
  Wire.setWireTimeout(3000, true); // Comment this line out if running on BenchTwin, does not support Wire library
}

void loop() {
  unsigned long sweepStart = millis();
  runSweep();

  while (millis() - sweepStart < SWEEP_PERIOD_MS) {
    delay(50);
  }
}
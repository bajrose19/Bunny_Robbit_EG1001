/*
 * BunnyRobbit - Soil Moisture Logging & Display Platform (SLDP)
 * By: Rose Bajracharya
 *
 * This program controls an autonomous rover that drives across a garden plot,
 * periodically lowering a soil moisture sensor to take readings. Results are
 * displayed on a 16x2 LCD screen, stored in memory, and can be retrieved via
 * Serial. An ultrasonic sensor detects walls/obstacles and attempts to steer
 * around them before halting if no clear path is found.
 *
 * Hardware:
 *   - Arduino Mega (or compatible)
 *   - Adafruit Motor Shield v2 (I2C)
 *   - 2x DC drive motors (left/right)
 *   - 1x DC motor for sensor arm (Motor 4)
 *   - HC-SR04 ultrasonic distance sensor (pins 22/23)
 *   - Capacitive soil moisture sensor (analog pin A1)
 *   - 16x2 I2C LCD display (address 0x27)
 */

#include <Wire.h>
#include <Adafruit_MotorShield.h>
#include <LiquidCrystal_I2C.h>

// ─── Pin Definitions ──────────────────────────────────────────────────────────

const int trigPin = 22;   // Ultrasonic sensor TRIG output pin
const int echoPin = 23;   // Ultrasonic sensor ECHO input pin

const int sensorPin = A1; // Analog input pin for the soil moisture sensor

// ─── Global State ─────────────────────────────────────────────────────────────

int rawValue = 0;         // Most recent raw ADC reading from the moisture sensor

// LCD object: I2C address 0x27, 16 columns, 2 rows
LiquidCrystal_I2C lcd(0x27, 16, 2);

// Storage array for moisture category labels recorded at each plot position
// Supports up to 100 readings, each label up to 9 characters + null terminator
char storedValues[100][10];
int index = 0;            // Number of readings stored so far

// ─── Moisture Calibration Constants ───────────────────────────────────────────
// Raw ADC values from sensor calibration:
//   Higher value = drier (less conductance)
//   Lower value  = wetter (more conductance)

const int AIR_VALUE   = 600;  // Sensor reading in open air (0% moisture reference)
const int DRY_LIMIT   = 500;  // Upper threshold for "dry" soil
const int WET_LIMIT   = 380;  // Upper threshold for "wet" soil
const int WATER_LIMIT = 260;  // Reading when sensor is submerged in water (100% reference)

// ─── Sampling Parameters ──────────────────────────────────────────────────────

const int SAMPLE_COUNT    = 5;    // Number of samples to average (currently unused; checkMoisture uses 10)
const int SAMPLE_DELAY_MS = 100;  // Delay between samples in milliseconds (currently unused)

// ─── Timing Constants ─────────────────────────────────────────────────────────

const unsigned long DISPLAY_HOLD_MS = 3000; // Duration (ms) to hold a reading on the LCD

// ─── Runtime Variables ────────────────────────────────────────────────────────

int  plotNumber = 0;    // Counter tracking which plot position the rover is on
bool wall       = false; // True when an obstacle is detected within range

// ─── Motor Shield & Motor Objects ─────────────────────────────────────────────

Adafruit_MotorShield AFMS = Adafruit_MotorShield(); // Default I2C address (0x60)

Adafruit_DCMotor *MotorLeft   = AFMS.getMotor(1); // Left drive wheel (Motor port 1)
Adafruit_DCMotor *MotorRight  = AFMS.getMotor(2); // Right drive wheel (Motor port 2)
Adafruit_DCMotor *MotorSensor = AFMS.getMotor(4); // Sensor arm lift motor (Motor port 4)


// ─────────────────────────────────────────────────────────────────────────────
// distanceSensor()
//
// Fires the HC-SR04 ultrasonic sensor and returns the measured distance in cm.
// Sends a 10 µs HIGH pulse on trigPin, then times the resulting echo on echoPin.
// Returns 999 if no echo is received within the 30 ms timeout (open space or error).
// ─────────────────────────────────────────────────────────────────────────────
int distanceSensor() {
  long duration;
  int distance;

  // Ensure trig pin is LOW before sending pulse
  digitalWrite(trigPin, LOW);
  delayMicroseconds(2);

  // Send a 10 µs HIGH pulse to trigger the ultrasonic burst
  digitalWrite(trigPin, HIGH);
  delayMicroseconds(10);
  digitalWrite(trigPin, LOW);

  // Measure the echo pulse width; timeout at 30,000 µs (~5 m max range)
  duration = pulseIn(echoPin, HIGH, 30000);
  if (duration == 0) {
    return 999; // No echo received — treat as out-of-range
  }

  // Convert duration to distance: distance = (duration × speed_of_sound) / 2
  // Speed of sound ≈ 0.0343 cm/µs; divide by 2 for round-trip
  distance = duration * 0.0343 / 2;
  return distance;
}

// ─────────────────────────────────────────────────────────────────────────────
// detectWall()
//
// Checks whether an obstacle is within 50 cm using the ultrasonic sensor.
// Updates the global `wall` flag and returns true if an obstacle is detected.
// ─────────────────────────────────────────────────────────────────────────────
bool detectWall() {
  if (distanceSensor() <= 50) {
    wall = true;
    return true;
  } else {
    wall = false;
    return false;
  }
}


// ─────────────────────────────────────────────────────────────────────────────
// Movement Functions
//
// Each function sets both drive motors to produce the desired direction.
// Note: Left motor uses BACKWARD for physical forward motion due to its
// mounting orientation being mirrored relative to the right motor.
// ─────────────────────────────────────────────────────────────────────────────

// Drive both wheels forward
void forward() {
  MotorLeft->run(BACKWARD);  // Left motor is physically reversed
  MotorRight->run(FORWARD);
}

// Drive both wheels backward
void backward() {
  MotorLeft->run(FORWARD);
  MotorRight->run(BACKWARD);
}

// Pivot left in place (both motors spin the same direction)
void left() {
  MotorLeft->run(BACKWARD);
  MotorRight->run(BACKWARD);
}

// Pivot right in place (both motors spin the same direction)
void right() {
  MotorLeft->run(FORWARD);
  MotorRight->run(FORWARD);
}

// Cut power to both drive motors (coast to stop)
void stop() {
  MotorLeft->run(RELEASE);
  MotorRight->run(RELEASE);
}


// ─────────────────────────────────────────────────────────────────────────────
// Sensor Arm Functions
//
// MotorSensor drives a small arm/rack that lowers and raises the moisture probe.
// A 1200 ms run time moves the arm through its full travel range.
// ─────────────────────────────────────────────────────────────────────────────

// Lower the sensor arm into the soil
void sensorDown() {
  MotorSensor->run(FORWARD);
  delay(1200);               // Run for 1.2 s to reach the bottom of travel
  MotorSensor->run(RELEASE); // Stop motor and coast
}

// Raise the sensor arm back to the home (up) position
void sensorUp() {
  MotorSensor->run(BACKWARD);
  delay(1200);               // Run for 1.2 s to reach the top of travel
  MotorSensor->run(RELEASE);
}


// ─────────────────────────────────────────────────────────────────────────────
// readMoisture()
//
// Returns a single raw ADC reading (0–1023) from the capacitive moisture sensor.
// Higher values indicate drier soil; lower values indicate wetter soil.
// ─────────────────────────────────────────────────────────────────────────────
int readMoisture() {
  return analogRead(sensorPin);
}

// ─────────────────────────────────────────────────────────────────────────────
// moistureStatus(value)
//
// Converts a raw ADC moisture reading into a human-readable category string.
// Maps the raw value onto a 0–100% scale using AIR_VALUE and WATER_LIMIT as
// the dry and wet calibration endpoints, then classifies:
//   0–32%  → "DRY"
//   33–65% → "WET"
//   66–100% → "WATER"
//
// The resulting label is also saved into storedValues[] for later retrieval.
// Returns a pointer to the category string literal.
// ─────────────────────────────────────────────────────────────────────────────
const char* moistureStatus(int value) {
  // Map raw ADC value to a 0–100 percentage
  // map() extrapolates linearly between the two calibration endpoints
  int percent = map(value, AIR_VALUE, WATER_LIMIT, 0, 100);
  percent = constrain(percent, 0, 100); // Clamp to valid range

  if (percent < 33) {
    strcpy(storedValues[index], "DRY");
    index++;
    return "DRY";
  }
  else if (percent < 66) {
    strcpy(storedValues[index], "WET");
    index++;
    return "WET";
  }
  else {
    strcpy(storedValues[index], "WATER");
    index++;
    return "WATER";
  }
}

// ─────────────────────────────────────────────────────────────────────────────
// displayMoistureLCD(value, status)
//
// Updates the 16×2 LCD with the current moisture reading and its status label.
//   Row 0: "Status:       "  (label header)
//   Row 1: <status>   <raw value>
// ─────────────────────────────────────────────────────────────────────────────
void displayMoistureLCD(int value, const char* status) {
  lcd.setCursor(0, 0);
  lcd.print("Status:       "); // Clear any previous row 0 content

  lcd.setCursor(8, 1);
  lcd.print(value);            // Print raw ADC value in the right portion of row 1

  lcd.setCursor(0, 1);
  lcd.print(status);           // Print category label at start of row 1
}

// ─────────────────────────────────────────────────────────────────────────────
// displayErrorLCD()
//
// Shows an error message on the LCD when the rover cannot find a clear path.
// Displays the current ultrasonic distance reading so the operator can diagnose
// which obstacle is blocking movement.
//   Row 0: "Error:  <dist>cm"
// ─────────────────────────────────────────────────────────────────────────────
void displayErrorLCD() {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Error:       "); // Error header with padding
  lcd.setCursor(7, 0);
  lcd.print(distanceSensor()); // Live distance reading in cm
  lcd.setCursor(10, 0);
  lcd.print("cm");
}

// ─────────────────────────────────────────────────────────────────────────────
// checkMoisture()
//
// Takes 10 raw moisture readings, averages them to reduce noise, determines the
// moisture category, and updates the LCD display.
// The averaged value and category are also stored in storedValues[] via
// moistureStatus().
// ─────────────────────────────────────────────────────────────────────────────
int checkMoisture() {
  int avg = 0;

  // Accumulate 10 readings for averaging
  for (int i = 0; i < 10; i++) {
    avg += readMoisture();
  }
  avg /= 10; // Compute the mean

  // Classify and store the result
  const char* status = moistureStatus(avg);

  // Update the LCD with the averaged reading and its label
  displayMoistureLCD(avg, status);
}

// ─────────────────────────────────────────────────────────────────────────────
// isDetectWall()
//
// Wall-avoidance routine. Called when an obstacle is detected. Attempts to
// steer around the obstacle using a left-then-right strategy:
//
//   1. Stop and turn left ~90°
//   2. If still blocked, turn right ~180° (net ~90° right from start)
//   3. If still blocked, halt and show error on LCD
//
// Returns true only if all avoidance attempts fail and the rover is stuck.
// Returns false if a clear path was found.
// ─────────────────────────────────────────────────────────────────────────────
bool isDetectWall() {
  if (detectWall()) {
    // Obstacle detected — stop and attempt to turn left
    stop();
    delay(500);
    left();
    delay(1000);  // ~90° left pivot at current motor speed
    stop();
    delay(500);

    if (detectWall()) {
      // Still blocked after turning left — try turning right instead
      right();
      delay(2000); // ~180° right pivot (net ~90° right from original heading)
      stop();
      delay(500);

      if (detectWall()) {
        // Blocked in all tested directions — halt and display error
        stop();
        displayErrorLCD();
        return true; // Signal that the rover is stuck
      }
    }
  }
  return false; // A clear path was found
}


// ─────────────────────────────────────────────────────────────────────────────
// checkSerial()
//
// Processes incoming Serial commands (non-blocking).
// Currently supported commands:
//   "list" — Prints all stored moisture readings to Serial, numbered from 1.
//             Reports "No values stored yet." if no readings have been taken.
// ─────────────────────────────────────────────────────────────────────────────
void checkSerial() {
  if (!Serial.available()) return; // Nothing to read — return immediately

  String cmd = Serial.readStringUntil('\n');
  cmd.trim(); // Remove trailing whitespace/newline

  if (cmd.length() == 0) return; // Ignore empty input

  if (cmd == "list") {
    if (index == 0) {
      Serial.println("No values stored yet.");
      return;
    }
    // Print each stored reading with a 1-based index
    for (int i = 0; i < index; i++) {
      Serial.print(i + 1);
      Serial.print(": ");
      Serial.println(storedValues[i]);
    }
  }
}


// ─────────────────────────────────────────────────────────────────────────────
// mainMovement()
//
// Performs one complete plot-sampling cycle:
//   1. Drive forward for 2.5 seconds to reach the next plot position
//   2. Stop and lower the moisture sensor into the soil
//   3. Wait 1 second for the sensor to settle
//   4. Take and display a moisture reading
//   5. Wait 1.5 seconds so the LCD reading can be observed
//   6. Raise the sensor arm back to home position
//   7. Wait 1 second before the next loop iteration
// ─────────────────────────────────────────────────────────────────────────────
void mainMovement() {
  forward();
  delay(2500);     // Travel to the next sampling position

  stop();
  sensorDown();    // Lower sensor arm into soil
  delay(1000);     // Allow sensor to stabilize in soil

  checkMoisture(); // Read, classify, and display moisture data

  delay(1500);     // Hold display for visual inspection

  sensorUp();      // Retract sensor arm to travel position
  delay(1000);     // Allow arm to fully retract before moving
}


// ─────────────────────────────────────────────────────────────────────────────
// setup()
//
// One-time initialization:
//   - Start the Motor Shield and set motor speeds
//   - Configure ultrasonic sensor pins
//   - Initialize Serial communication at 9600 baud
//   - Initialize and display startup message on the LCD
// ─────────────────────────────────────────────────────────────────────────────
void setup() {
  AFMS.begin(); // Initialize Motor Shield over I2C

  // Set drive motor speeds (0–255; 70 gives moderate, controllable speed)
  MotorLeft->setSpeed(70);
  MotorRight->setSpeed(70);

  // Set sensor arm motor speed (150 gives reliable arm movement)
  MotorSensor->setSpeed(150);

  // Configure ultrasonic sensor pins
  pinMode(trigPin, OUTPUT);
  pinMode(echoPin, INPUT);

  // Start Serial for debugging and the "list" command
  Serial.begin(9600);

  // Initialize LCD and show a startup splash screen
  lcd.init();
  lcd.backlight();
  lcd.setCursor(0, 0);
  lcd.print("System Start");
  delay(1000);   // Hold splash for 1 second
  lcd.clear();
}


// ─────────────────────────────────────────────────────────────────────────────
// loop()
//
// Main control loop, runs continuously after setup():
//   1. Check for incoming Serial commands (e.g., "list")
//   2. If no wall is detected, clear the LCD and run one sampling cycle
//   3. If a wall is detected, stop motors and display the error until cleared
// ─────────────────────────────────────────────────────────────────────────────
void loop() {
  checkSerial(); // Handle any queued Serial commands

  if (!detectWall()) {
    // Path is clear — perform the next plot measurement cycle
    lcd.clear();
    mainMovement();
  }
  else {
    // Obstacle detected — halt and show distance on LCD until it's resolved
    stop();
    displayErrorLCD();
    delay(1000); // Brief pause before re-checking
  }
}

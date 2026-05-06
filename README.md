# BunnyRobbit — Soil Moisture Logging & Display Platform

BunnyRobbit is an Arduino-based autonomous rover designed to move across a garden plot, lower a soil moisture sensor into the soil, take a reading, classify the moisture level, and display the result on a 16x2 LCD screen. The rover also uses an ultrasonic sensor to detect obstacles or walls and stop when the path is blocked.

This project was created for the SLDP design project by Rose Bajracharya, Nathan Yin, Yuri Kim, and Zacaria Moustafa.

## Features

- Drives forward between soil sampling locations
- Lowers and raises a moisture sensor using a motorized sensor arm
- Takes multiple moisture readings and averages them for better accuracy
- Classifies soil condition as `DRY`, `WET`, or `WATER`
- Displays the moisture status and raw sensor value on a 16x2 I2C LCD
- Detects nearby walls or obstacles using an HC-SR04 ultrasonic sensor
- Stores up to 100 moisture status readings in memory
- Supports a Serial Monitor command to list stored readings

## Hardware Used

- Arduino Mega or compatible Arduino board
- Adafruit Motor Shield v2
- 2 DC motors for rover movement
- 1 DC motor for the sensor arm
- HC-SR04 ultrasonic distance sensor
- Capacitive soil moisture sensor
- 16x2 I2C LCD display
- Wires, battery pack, chassis, and mechanical sensor-lowering mechanism

## Pin and Port Setup

| Component | Arduino / Shield Connection |
|---|---|
| Ultrasonic TRIG | Pin 22 |
| Ultrasonic ECHO | Pin 23 |
| Soil moisture sensor | Analog pin A1 |
| Left drive motor | Motor Shield M1 |
| Right drive motor | Motor Shield M2 |
| Sensor arm motor | Motor Shield M4 |
| I2C LCD | SDA/SCL, address `0x27` |

## Required Libraries

Install these libraries in the Arduino IDE before uploading:

- `Wire` — built into Arduino
- `Adafruit Motor Shield V2 Library`
- `LiquidCrystal_I2C`

In the Arduino IDE, go to:

```text
Sketch > Include Library > Manage Libraries
```

Then search for and install the required libraries.

## How the Program Works

When the rover starts, the LCD displays `System Start`. After initialization, the main loop continuously checks for obstacles. If the path is clear, the rover moves forward, stops, lowers the moisture sensor, waits for the sensor to stabilize, reads the soil moisture level, displays the result, raises the sensor, and repeats the process.

If the ultrasonic sensor detects an obstacle within 50 cm, the rover stops and shows an error message with the current distance reading on the LCD.

## Moisture Classification

The moisture sensor returns a raw analog value from 0 to 1023. Higher values represent drier conditions, while lower values represent wetter conditions.

The code maps the raw reading to a percentage using these calibration constants:

```cpp
const int AIR_VALUE   = 600;
const int DRY_LIMIT   = 500;
const int WET_LIMIT   = 380;
const int WATER_LIMIT = 260;
```

The mapped percentage is classified as:

| Moisture Percent | Status |
|---|---|
| 0–32% | `DRY` |
| 33–65% | `WET` |
| 66–100% | `WATER` |

These values may need to be recalibrated depending on the specific sensor, soil type, and testing environment.

## Serial Monitor Command

The project supports one Serial Monitor command:

```text
list
```

Typing `list` into the Serial Monitor prints all stored moisture status readings in order.

Example output:

```text
1: DRY
2: WET
3: WATER
```

Use a baud rate of `9600` in the Serial Monitor.

## Uploading the Code

1. Open `SLDP_8_Bunny_Robbit.ino` in the Arduino IDE.
2. Select the correct board, such as `Arduino Mega`.
3. Select the correct port.
4. Install the required libraries.
5. Upload the code.
6. Open the Serial Monitor at `9600` baud to view or list stored data.

## File Structure

```text
SLDP_8_Bunny_Robbit/
└── SLDP_8_Bunny_Robbit.ino
```

## Important Notes

- The left motor is intentionally reversed in the code because of its physical mounting direction.
- The rover currently stops when a wall is detected in the main loop.
- The code includes a wall-avoidance function named `isDetectWall()`, but the current `loop()` does not call it.
- The `checkMoisture()` function is declared as `int`, but it does not return a value. It can be changed to `void`, or it can return the averaged moisture reading.
- The storage array can hold 100 readings. A bounds check should be added before storing more readings.
- The constants `SAMPLE_COUNT` and `SAMPLE_DELAY_MS` are defined but not currently used in `checkMoisture()`.

## Possible Future Improvements

- Use the existing wall-avoidance function in the main loop so the rover can actively steer around obstacles
- Add a limit switch or encoder to make the sensor arm movement more precise
- Store raw moisture values along with the status labels
- Save readings to an SD card or transmit them wirelessly
- Add a plot number or timestamp to each stored reading
- Add bounds checking to prevent storing more than 100 readings
- Make the moisture thresholds adjustable without editing the code

## Project Purpose

The goal of BunnyRobbit is to automate soil moisture checking so that garden or field conditions can be measured more consistently. Instead of manually testing each location, the rover moves across the area, lowers the probe, records the moisture condition, and displays the result for quick interpretation.

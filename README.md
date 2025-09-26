# Portable GHG Analyzer for Agricultural Field Research

![Device in Action](https://github.com/FazeelNizam/portable_ghg_analyzer/blob/main/Field.jpg)
![Device in Action](https://github.com/FazeelNizam/portable_ghg_analyzer/blob/main/Readings.jpg)


## 1. Project Overview

This repository contains the complete firmware for a portable, standalone Greenhouse Gas (GHG) Analyzer, developed as part of an MSc thesis on GHG emissions from agricultural sources, such as paddy fields.

The device is designed for in-field use, allowing researchers to conduct measurements on multiple sample chambers. It features a user-friendly interface for calibrating each chamber and logging data with a precise, automated workflow. The current version measures **CO2 concentration, temperature, and humidity**, with a hardware and software architecture designed for future expansion to include Methane (CH4) and Nitrous Oxide (NOx) sensors.

---

## 2. Key Features

-   **Standalone & Portable:** Fully operable in the field with a keypad for input and an OLED screen for a clear user interface.
-   **Multi-Chamber Management:** Calibrate, store, and log data for numerous distinct sample chambers, each with its own data file.
-   **Automated Measurement Workflow:** The device automates the entire process:
    1.  Circulates air within the chamber using a relay-controlled pump.
    2.  Allows a stabilization period for sensor accuracy.
    3.  Takes final readings and logs the data.
-   **Robust Data Logging:** Saves timestamped measurement data in `.csv` format to a removable Micro SD card for easy data retrieval and analysis.
-   **Persistent Calibration:** Stores individual chamber calibration data on the ESP32's internal SPIFFS file system, so it's not lost on power down.
-   **Real-Time Clock (RTC):** Ensures every data point is accurately timestamped for reliable time-series analysis.
-   **Extensible Design:** The code and low-cost hardware are structured to easily accommodate additional gas sensors (CH4, NOx) in the future.

---

## 3. Hardware & Components

| Component | Purpose |
| :--- | :--- |
| **ESP32** | Main microcontroller for processing, I/O, and display control. |
| **SH1106 OLED Display** | Provides the user interface for menus, status, and readings. |
| **4x4 Matrix Keypad** | User input for navigating menus and entering chamber IDs. |
| **MH-Z19C NDIR Sensor** | High-accuracy CO2 measurement. |
| **Adafruit SHT31 Sensor** | Measures the temperature and humidity of the circulated chamber air. |
| **PCF8563 RTC Module** | Maintains accurate date and time for data logging. |
| **MicroSD Card Module** | Stores chamber measurement data in `.csv` files. |
| **Relay Module**| Controls an external air pump for gas circulation. |

### Circuit Diagram

![Circuit Diagram](https://github.com/FazeelNizam/portable_ghg_analyzer/blob/main/Schemetic.png)

---

## 4. How It Works

The device operates as a finite-state machine controlled via the keypad.

### a. Main Menu

Upon startup, the user is presented with the main menu:
-   **Log Data (B):** Enter the measurement mode.
-   **Calibrate (C):** Enter the calibration mode for a new or existing chamber.
-   **Delete Data (D):** Clear all calibration and measurement data.

![OLED Main Menu](https://github.com/FazeelNizam/portable_ghg_analyzer/blob/main/OutSide.jpg)

### b. Calibration Workflow

1.  User selects 'C' to calibrate.
2.  The device prompts for a numeric Chamber ID.
3.  If the ID is new, it begins the calibration sequence. If the ID exists, it asks for confirmation to overwrite.
4.  The device activates a relay to run an air pump for 120 seconds, circulating ambient air.
5.  The pump is deactivated, and the device waits for 70 seconds for the CO2 reading to stabilize.
6.  The final CO2, temperature, and humidity readings are saved as the calibration reference for that chamber in a text file on the SPIFFS.
7.  A corresponding `.csv` file is created on the SD card with the correct headers.

### c. Data Logging Workflow

1.  User selects 'B' to log data and enters the desired Chamber ID.
2.  The device performs the same automated workflow as calibration (120s air circulation, 70s stabilization).
3.  After taking the final readings, it retrieves the initial calibration CO2 value from SPIFFS.
4.  It appends a new line to the corresponding `chamber[ID].csv` file on the SD card containing: `Date, Time, Calibrated CO2, Measured CO2, Temperature, Humidity`.

### d. File System

-   **SPIFFS (Internal Flash):** Used to store persistent configuration and calibration data. This is ideal for settings you don't want to lose.
    -   `/ch[ID].txt`: Stores the calibration CO2 value for each chamber.
    -   `/chamber_count.txt`: Keeps track of the total number of calibrated chambers.
-   **SD Card (External Storage):** Used for bulk data logging. The removable nature makes it perfect for transferring large datasets for analysis.
    -   `/chamber[ID].csv`: The main data log for each chamber.

---

## 5. Software & Installation

### Required Libraries
Install the following libraries through the Arduino IDE Library Manager:
-   `Keypad` by Mark Stanley, Alexander Brevig
-   `Rtc_Pcf8563` by Fabien V Rig Heyd
-   `Adafruit SHT31 Library` by Adafruit
-   `Adafruit GFX Library` by Adafruit
-   `Adafruit SH110X` by Adafruit

### Setup
1.  Connect all hardware components as defined by the pin constants at the top of the `.ino` file.
2.  Install the required libraries in the Arduino IDE.
3.  **Optional:** Before the first use, uncomment the `rtc.setDate(...)` and `rtc.setTime(...)` lines in `setup()` to set the correct time on the RTC module. Upload the code once, then comment them out and re-upload to prevent the time from resetting on every boot.
4.  Upload the main sketch to the ESP32.
5.  The device is now ready for calibration and field use.

---

## 6. Future Development

-   **Integrate CH4 and NOx Sensors:** Add analog or I2C sensors for Methane and Nitrous Oxide to provide a more complete GHG profile.
-   **Battery Management:** Implement a battery power system with voltage monitoring for true portability.
-   **Data Export Options:** Add a feature to dump data over the serial port as an alternative to removing the SD card.

#include <Keypad.h>
#include <Wire.h>
#include <Rtc_Pcf8563.h>
#include <FS.h>
#include <SPIFFS.h>
#include "SD.h"
#include "SPI.h"
#include "Adafruit_SHT31.h"
#include <HardwareSerial.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SH110X.h>

// OLED Display -------------------------------------------------------------------

// OLED display dimensions
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET -1  // No reset pin

// Initialize OLED display object
Adafruit_SH1106G display = Adafruit_SH1106G(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

// MHZ19C Sensor ------------------------------------------------------------------

// Pin definitions
#define RXD2 16  // MH-Z19C TX -> ESP32 RX
#define TXD2 17  // MH-Z19C RX <- ESP32 TX
#define CALIB_PIN 4  // HD pin for manual zero calibration
#define D1 2 // Relay Pin 01
#define D2 15 // Relay Pin 02

// UART port
HardwareSerial mhz19(2);  // Use UART2

// Commands
byte readCO2[] = { 0xFF, 0x01, 0x86, 0x00, 0x00, 0x00, 0x00, 0x00, 0x79 };
byte autoCalibOn[] = { 0xFF, 0x01, 0x79, 0xA0, 0x00, 0x00, 0x00, 0x00, 0xE6 };
byte autoCalibOff[] = { 0xFF, 0x01, 0x79, 0x00, 0x00, 0x00, 0x00, 0x00, 0x86 };
byte response[9];

// SD Card Module ------------------------------------------------------------------

//CS pin definition
#define CS 5

// SHT3x Sensor --------------------------------------------------------------------

// Sensor object
Adafruit_SHT31 sht3x = Adafruit_SHT31();

// RTC object
Rtc_Pcf8563 rtc;

const byte ROWS = 4; //four rows
const byte COLS = 4; //four columns
char keys[ROWS][COLS] = {
  {'1','2','3','A'},
  {'4','5','6','B'},
  {'7','8','9','C'},
  {'*','0','#','D'}
};

byte rowPins[ROWS] = {32, 33, 25, 26};
byte colPins[COLS] = {27, 14, 12, 13};
//Create an object of keypad
Keypad keypad = Keypad( makeKeymap(keys), rowPins, colPins, ROWS, COLS );

// --- State Variables ---
enum Mode {
  MAIN_MENU,
  LOGGING,
  CALIBRATION,
  SET_RTC
};

Mode currentMode = MAIN_MENU;

String inputBuffer = "";
bool calibrationMode = false;
bool calibrationProcess = false;
bool addAnotherChamber = false;
bool awaitingOverwriteDecision = false;
bool awaitingDeleteConfirmation = false;
int pendingOverwriteID = -1;
int chamberCount = 0;


void setup() {
  Serial.begin(9600);
  mhz19.begin(9600, SERIAL_8N1, RXD2, TXD2);
  delay(100);
  mhz19.write(autoCalibOff, 9);
  delay(100);
  pinMode(CALIB_PIN, OUTPUT);
  pinMode(CS, OUTPUT);
  pinMode(D1, OUTPUT);
  pinMode(D2, OUTPUT);
  digitalWrite(CS, HIGH);
  digitalWrite(D1, HIGH);
  digitalWrite(D2, HIGH);
  digitalWrite(CALIB_PIN, HIGH);  // keep idle high
  
  // Turn off auto calibration
  mhz19.write(autoCalibOff, 9);

  // // Uncomment to set date and time --------------------------------
  // // Clear out all the registers
  // rtc.initClock();

  // // Set date: day, weekday, month, century, year
  // rtc.setDate(18, 5, 7, 0, 25);

  // // Set time: hr, min, sec
  // rtc.setTime(10, 6, 0);

  SPI.begin();

  // // Initialize the display
  // if (!display.begin(0x3C, true)) {
  //   Serial.println("OLED init failed. Check wiring or I2C address.");
  //   while (1);
  // }

  // Initialize OLED display
  while (!display.begin(0x3C, true)) {
  display.println("Could not connect to OLED");
  display.println("Please check connection...");
  delay(2000);
  }

  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SH110X_WHITE);
  display.setCursor(0, 0);

  // SD Card initialization
  display.println("Connecting SD Card...");
  display.display();
  while (!SD.begin(CS)) {
    clearOLED();
    display.println("Please insert SD card");
    display.println("Retrying...");
    display.display();
    delay(2000);
  }
  display.println("SD Card initialized.");
  display.display();

  // SPIFFS mount
  delay(1000);
  clearOLED();
  display.println("Mounting SPIFFS");
  display.display();
  while (!SPIFFS.begin(true)) {
    display.println("SPIFFS mount failed!");
    display.println("Retrying...");
    display.display();
    delay(2000);
  }
  display.println("SPIFFS mounted.");
  display.display();

  // SHT3x sensor connection  
  delay(1000);
  clearOLED();
  display.println("Connecting to SHT3x");
  display.display();
  while (!sht3x.begin(0x44)) {
    display.println("Could not connect to SHT3x sensor");
    display.println("Please check connection");
    display.println("Retrying...");
    display.display();
    delay(2000); // Wait and retry
  }
  display.println("SHT3x sensor connected.");
  display.display();

  // Warm up CO2 Sensor
  delay(1000);
  clearOLED();
  for(int i = 70; i <= 0; i--){
    display.clearDisplay();
    display.setCursor(0, 0);
    display.setTextSize(1);
    display.setTextColor(SH110X_WHITE);
    display.println("Warming Up MHZ-19C sensor");
    display.println("Time Left: ");
    display.print(i);
    display.println(" sec");
    display.display();
    delay(1000);
  }

  chamberCount = loadChamberCount();
  display.println("System ready.");
  display.display();
  delay(2000);
  clearOLED();

  // Create files with headers if they don’t exist
  for (int i = 1; i <= chamberCount; i++) {
    String filename = "/chamber" + String(i) + ".csv";
    if (!SD.exists(filename)) {
      File file = SD.open(filename, FILE_WRITE);
      if (file) {
        file.println("Date,Time,CO2(Calibrated),CO2,Temperature,Humidity");
        file.close();
        display.println("Created file:");
        display.println(filename);  
        display.display();
      }
    }
  }
  
  showMainMenu();
}

// ============ DISPLAY AND MENU FUNCTIONS ============

// Function declarations
void updateChamberCount();

void clearOLED() {
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SH110X_WHITE);
  display.setCursor(0, 0);
}

void showMainMenu() {
  clearOLED();
  if (chamberCount == 0) {
    display.println("No calibration data");
    display.println("Select 'C' to calibrate");
    display.display();
  } else {
    display.println("  === MAIN MENU ===");
    display.println(" B: Log Data");
    display.println(" C: Calibrate");
    display.println(" D: Delete Data");
    display.display();
  }
}

// ============ MAIN LOOP AND HANDLERS ============

void loop() {
  char key = keypad.getKey();
  if (!key) return;

  // ============ Handle Main Menu Selection ============
  if (currentMode == MAIN_MENU) {
    handleMainMenu(key);
    return;
  }

  // ============ Handle Logging Mode ============
  if (currentMode == LOGGING) {
    handleLoggingMode(key);
    return;
  }

  // ============ Handle Calibration Mode ============
  if (currentMode == CALIBRATION) {
    handleCalibrationMode(key);
    return;
  }
}

void handleMainMenu(char key) {
  switch (key) {
    case 'B':
      if (chamberCount == 0) {
        clearOLED();
        display.println("No chambers calibrated.");
        display.println("Please calibrate first.");
        display.display();
        delay(2000);
        showMainMenu();
        return;
      }
      clearOLED();
      display.println("--- LOGGING MODE ---");
      display.println("Enter Chamber ID (1-" + String(chamberCount) + ")");
      display.setCursor(0, 43);
      display.println("Exit: '*'");
      display.println("Confirm: '#'");
      display.display();
      inputBuffer = "";
      currentMode = LOGGING;
      break;

    case 'C':
      clearOLED();
      display.println("--- CALIBRATION MODE ---");
      display.println("Exit: '*'");
      display.println("Start: '#'");
      display.display();
      inputBuffer = "";
      calibrationMode = true;
      calibrationProcess = true;
      currentMode = CALIBRATION;
      break;

    case 'D':
      if (chamberCount == 0) {
        clearOLED();
        display.println("No data to delete.");
        display.display();
        delay(2000);
        showMainMenu();
        return;
      }
      clearOLED();
      display.println("Delete ALL chamber data?");
      display.println("Cancel: '*'");
      display.println("Confirm: '#'");
      display.display();
      awaitingDeleteConfirmation = true;
      break;

    case '*':
      if (awaitingDeleteConfirmation) {
        clearOLED();
        display.println("Delete canceled.");
        display.display();
        delay(2000);
        awaitingDeleteConfirmation = false;
        showMainMenu();
      }
      break;

    case '#':
      if (awaitingDeleteConfirmation) {
        clearCalibrationData();
        awaitingDeleteConfirmation = false;
        showMainMenu();
      }
      break;

    default:
      if (!awaitingDeleteConfirmation) {
        clearOLED();
        display.println("Invalid option.");
        display.println("Select B, C, or D.");
        display.display();
        delay(2000);
        showMainMenu();
      }
      break;
  }
}

void handleLoggingMode(char key) {
  if (isDigit(key)) {
    inputBuffer += key;
    clearOLED();
    display.println("Chamber ID: ");
    display.println(inputBuffer);
    display.setCursor(0, 43);
    display.println("Exit: '*'");
    display.println("Confirm: '#'");
    display.display();
  } else if (key == '#') {
    if (validateAndLogChamber()) {
      // Success handled in function
    }
    resetToMainMenu();
  } else if (key == '*') {
    clearOLED();
    display.println("Exited logging mode.");
    display.display();
    delay(2000);
    resetToMainMenu();
  }
}

void handleCalibrationMode(char key) {
  if (calibrationProcess) {
    handleCalibrationStart(key);
    return;
  }

  if (awaitingOverwriteDecision) {
    handleOverwriteDecision(key);
    return;
  }

  if (addAnotherChamber) {
    handleAddAnotherChamber(key);
    return;
  }

  // Default calibration input handling
  if (isDigit(key)) {
    inputBuffer += key;
    displayChamberIdInput();
  } else if (key == '#') {
    processChamberIdInput();
  } else if (key == '*') {
    exitCalibrationMode();
  }
}

void handleCalibrationStart(char key) {
  if (key == '*') {
    exitCalibrationMode();
  } else if (key == '#') {
    clearOLED();
    display.println("Enter Chamber ID:");
    display.println("(digits only)");
    display.setCursor(0, 43);
    display.println("Exit: '*'");
    display.println("Confirm: '#'");
    display.display();
    calibrationProcess = false;
  }
}

void handleOverwriteDecision(char key) {
  if (key == '#') {
    // Overwrite existing chamber - DON'T increment count
    clearOLED();
    display.println("Updating chamber " + String(pendingOverwriteID));
    display.display();
    delay(1000);
    
    if (startCalibration(pendingOverwriteID)) {
      // No need to update chamber count for existing chambers
      clearOLED();
      display.println("Chamber updated.");
      display.println("Exit: '*'");
      display.println("Add Another: '#'");
      display.display();
      addAnotherChamber = true;
    } else {
      clearOLED();
      display.println("Calibration failed.");
      display.display();
      delay(2000);
      exitCalibrationMode();
    }
    awaitingOverwriteDecision = false;
    inputBuffer = "";
  } else if (key == '*') {
    // Enter different ID
    clearOLED();
    display.println("Enter different Chamber ID:");
    display.setCursor(0, 43);
    display.println("Exit: '*'");
    display.println("Confirm: '#'");
    display.display();
    awaitingOverwriteDecision = false;
    inputBuffer = "";
  }
}

void handleAddAnotherChamber(char key) {
  if (key == '*') {
    exitCalibrationMode();
  } else if (key == '#') {
    clearOLED();
    display.println("Enter next Chamber ID:");
    display.setCursor(0, 43);
    display.println("Exit: '*'");
    display.println("Confirm: '#'");
    display.display();
    addAnotherChamber = false;
    inputBuffer = "";
  }
}

// ============ HELPER FUNCTIONS ============

void displayChamberIdInput() {
  clearOLED();
  display.println("Chamber ID:");
  display.println(inputBuffer);
  display.setCursor(0, 43);
  display.println("Exit: '*'");
  display.println("Confirm: '#'");
  display.display();
}

void processChamberIdInput() {
  int id = inputBuffer.toInt();
  if (id <= 0) {
    clearOLED();
    display.println("Invalid ID.");
    display.println("Enter positive number.");
    display.display();
    delay(2000);
    inputBuffer = "";
    displayChamberIdInput();
    return;
  }

  if (chamberFileExists(id)) {
    clearOLED();
    display.println("Chamber " + String(id) + " exists.");
    display.println("Update: '#'");
    display.println("Different ID: '*'");
    display.display();
    pendingOverwriteID = id;
    awaitingOverwriteDecision = true;
    inputBuffer = "";
  } else {
    if (startCalibration(id)) {
      // Only increment chamber count for NEW chambers
      if (id > chamberCount) {
        chamberCount = id; // Set chamberCount to the highest chamber ID
      } else {
        // If adding a chamber with ID lower than current max, recalculate
        updateChamberCount();
      }
      saveChamberCount(chamberCount);
      clearOLED();
      display.println("Chamber " + String(id) + " calibrated.");
      display.println("Exit: '*'");
      display.println("Add Another: '#'");
      display.display();
      addAnotherChamber = true;
      inputBuffer = "";
    } else {
      clearOLED();
      display.println("Calibration failed.");
      display.display();
      delay(2000);
      exitCalibrationMode();
    }
  }
}

bool validateAndLogChamber() {
  int id = inputBuffer.toInt();
  if (id >= 1 && id <= chamberCount && chamberFileExists(id)) {
    if (logDataToFile(id)) {
      clearOLED();
      display.println("Data logged for");
      display.println("Chamber " + String(id));
      display.display();
      delay(2000);
      return true;
    } else {
      clearOLED();
      display.println("Logging failed.");
      display.display();
      delay(2000);
      return false;
    }
  } else {
    clearOLED();
    display.println("Invalid chamber ID.");
    display.println("Valid range: 1-" + String(chamberCount));
    display.display();
    delay(2000);
    return false;
  }
}

void exitCalibrationMode() {
  calibrationMode = false;
  calibrationProcess = false;
  awaitingOverwriteDecision = false;
  addAnotherChamber = false;
  inputBuffer = "";
  clearOLED();
  display.println("Exited calibration mode.");
  display.display();
  delay(2000);
  resetToMainMenu();
}

void resetToMainMenu() {
  currentMode = MAIN_MENU;
  inputBuffer = "";
  calibrationMode = false;
  calibrationProcess = false;
  awaitingOverwriteDecision = false;
  addAnotherChamber = false;
  awaitingDeleteConfirmation = false;
  showMainMenu();
}

// ============ DATA LOGGING FUNCTIONS ============

bool logDataToFile(int chamberID) {
  clearOLED();
  display.println("Starting data logging...");
  display.display();
  delay(1000);

  // Air circulation phase
  digitalWrite(D1, LOW);
  for (int i = 120; i >= 0; i--) {
    clearOLED();
    display.println("Circulating air");
    display.println("Time Left: " + String(i) + " sec");
    display.display();

    // Progress bar
    int barWidth = ((120 - i) * 120) / 120; // 120 pixels wide
    display.drawRect(0, 50, 120, 10, SH110X_WHITE);
    display.fillRect(1, 51, barWidth, 8, SH110X_WHITE);
    display.display();
    delay(1000);
  }
  
  clearOLED();
  display.println("Reading sensors...");
  display.display();
  digitalWrite(D1, HIGH);
  delay(2000);

  // First sensor reading
  float temp = sht3x.readTemperature();
  float hum = sht3x.readHumidity();
  temp = isnan(temp) ? 0.0 : temp;
  hum = isnan(hum) ? 0.0 : hum;

  clearOLED();
  display.println("Temperature: " + String(temp, 1) + " C");
  display.println("Humidity: " + String(hum, 1) + " %");
  display.println("Reading CO2...");
  display.display();

  float co2 = readMHZ19C();
  
  // CO2 stabilization period with progress bar
  for (int i = 0; i < 70; i++) {
    clearOLED();
    display.println("Temperature: " + String(temp, 1) + " C");
    display.println("Humidity: " + String(hum, 1) + " %");
    display.println("CO2 stabilizing...");
    
    // Progress bar
    int barWidth = (i * 120) / 70; // 120 pixels wide
    display.drawRect(0, 50, 120, 10, SH110X_WHITE);
    display.fillRect(1, 51, barWidth, 8, SH110X_WHITE);
    display.display();
    delay(1000);
  }

  // Final sensor readings
  temp = sht3x.readTemperature();
  hum = sht3x.readHumidity();
  temp = isnan(temp) ? 0.0 : temp;
  hum = isnan(hum) ? 0.0 : hum;
  co2 = readMHZ19C();

  clearOLED();
  display.println("Final readings:");
  display.println("Temp: " + String(temp, 1) + " C");
  display.println("Humidity: " + String(hum, 1) + " %");
  display.println("CO2: " + String(co2) + " ppm");
  display.display();
  delay(3000);

  // Retrieve calibration CO2 value
  float calibratedCO2 = 0;
  String calibFile = "/ch" + String(chamberID) + ".txt";
  if (SPIFFS.exists(calibFile)) {
    File calib = SPIFFS.open(calibFile, FILE_READ);
    if (calib) {
      while (calib.available()) {
        String line = calib.readStringUntil('\n');
        if (line.startsWith("CO2:")) {
          calibratedCO2 = line.substring(line.indexOf(":") + 1).toFloat();
          break;
        }
      }
      calib.close();
    }
  } else {
    clearOLED();
    display.println("Calibration file not found!");
    display.display();
    delay(2000);
    return false;
  }

  // Save data to SD card
  String filename = "/chamber" + String(chamberID) + ".csv";
  File file = SD.open(filename, FILE_APPEND);
  if (file) {
    file.print(rtc.formatDate());
    file.print(",");
    file.print(rtc.formatTime());
    file.print(",");
    file.print(calibratedCO2);
    file.print(",");
    file.print(co2);
    file.print(",");
    file.print(temp);
    file.print(",");
    file.println(hum);
    file.close();
    
    clearOLED();
    display.println("Data saved to:");
    display.println(filename);
    display.display();
    delay(2000);
    return true;
  } else {
    clearOLED();
    display.println("Failed to save data!");
    display.display();
    delay(2000);
    return false;
  }
}

// ============ CALIBRATION FUNCTIONS ============

bool startCalibration(int chamberID) {
  clearOLED();
  display.println("Starting calibration");
  display.println("Chamber " + String(chamberID));
  display.display();
  delay(2000);

  // Air circulation phase
  digitalWrite(D1, LOW);
  for (int i = 120; i >= 0; i--) {
    clearOLED();
    display.println("Circulating air");
    display.println("Time Left: " + String(i) + " sec");
    display.display();

    // Progress bar
    int barWidth = ((120 - i) * 120) / 120; // 120 pixels wide
    display.drawRect(0, 50, 120, 10, SH110X_WHITE);
    display.fillRect(1, 51, barWidth, 8, SH110X_WHITE);
    display.display();
    delay(1000);
  }
  
  clearOLED();
  display.println("Reading sensors...");
  display.display();
  digitalWrite(D1, HIGH);
  delay(2000);

  // First sensor reading
  float temp = sht3x.readTemperature();
  float hum = sht3x.readHumidity();
  temp = isnan(temp) ? 0.0 : temp;
  hum = isnan(hum) ? 0.0 : hum;

  clearOLED();
  display.println("Temperature: " + String(temp, 1) + " C");
  display.println("Humidity: " + String(hum, 1) + " %");
  display.println("Reading CO2...");
  display.display();

  float co2 = readMHZ19C();
  
  // CO2 stabilization period with progress bar
  for (int i = 0; i < 70; i++) {
    clearOLED();
    display.println("Temperature: " + String(temp, 1) + " C");
    display.println("Humidity: " + String(hum, 1) + " %");
    display.println("CO2 stabilizing...");
    
    // Progress bar
    int barWidth = (i * 120) / 70;
    display.drawRect(0, 50, 120, 10, SH110X_WHITE);
    display.fillRect(1, 51, barWidth, 8, SH110X_WHITE);
    display.display();
    delay(1000);
  }

  // Final readings
  temp = sht3x.readTemperature();
  hum = sht3x.readHumidity();
  temp = isnan(temp) ? 0.0 : temp;
  hum = isnan(hum) ? 0.0 : hum;
  co2 = readMHZ19C();

  clearOLED();
  display.println("Final readings:");
  display.println("Temp: " + String(temp, 1) + " C");
  display.println("Humidity: " + String(hum, 1) + " %");
  display.println("CO2: " + String(co2) + " ppm");
  display.display();
  delay(5000);

  // Create CSV file with headers if it doesn't exist
  String csvfilename = "/chamber" + String(chamberID) + ".csv";
  if (!SD.exists(csvfilename)) {
    File csvfile = SD.open(csvfilename, FILE_WRITE);
    if (csvfile) {
      csvfile.println("Date,Time,CO2(Calibrated),CO2,Temperature,Humidity");
      csvfile.close();
    } else {
      clearOLED();
      display.println("Failed to create CSV file!");
      display.display();
      delay(2000);
      return false;
    }
  }

  // Save calibration data to SPIFFS
  String filename = "/ch" + String(chamberID) + ".txt";
  
  // Remove old calibration file if it exists
  if (SPIFFS.exists(filename)) {
    SPIFFS.remove(filename);
  }

  File file = SPIFFS.open(filename, FILE_WRITE);
  if (!file) {
    clearOLED();
    display.println("Failed to save calibration!");
    display.display();
    delay(2000);
    return false;
  }

  file.println("Chamber ID: " + String(chamberID));
  file.println("Date: " + String(rtc.formatDate()));
  file.println("Time: " + String(rtc.formatTime()));
  file.println("Initial Temp: " + String(temp, 2) + " C");
  file.println("Initial Humidity: " + String(hum, 2) + " %");
  file.println("CO2: " + String(co2, 2) + " ppm");
  file.close();

  clearOLED();
  display.println("Calibration saved:");
  display.println(filename);
  display.display();
  delay(2000);
  
  return true;
}

// ============ FILE MANAGEMENT FUNCTIONS ============

bool calibrationExists() {
  File file = SPIFFS.open("/chamber_count.txt", FILE_READ);
  if (!file) return false;
  bool exists = file.available();
  file.close();
  return exists;
}

int loadChamberCount() {
  // Instead of relying on stored count, scan for actual chamber files
  updateChamberCount();
  return chamberCount;
}

void updateChamberCount() {
  int maxId = 0;
  
  File root = SPIFFS.open("/");
  if (root && root.isDirectory()) {
    File file = root.openNextFile();
    while (file) {
      String filename = file.name();
      
      // Check if it's a chamber file (starts with "/ch" or "ch" and ends with ".txt")
      if ((filename.startsWith("/ch") || filename.startsWith("ch")) && filename.endsWith(".txt")) {
        // Extract chamber ID from filename
        int startPos = filename.indexOf("ch") + 2;
        int endPos = filename.indexOf(".txt");
        
        if (startPos > 1 && endPos > startPos) {
          String idStr = filename.substring(startPos, endPos);
          int id = idStr.toInt();
          
          if (id > maxId) {
            maxId = id;
          }
        }
      }
      file.close();
      file = root.openNextFile();
    }
    root.close();
  }
  
  chamberCount = maxId;
}

void saveChamberCount(int count) {
  File file = SPIFFS.open("/chamber_count.txt", FILE_WRITE);
  if (file) {
    file.println(String(count));
    file.close();
  }
}

void clearCalibrationData() {
  clearOLED();
  display.println("Deleting all data...");
  display.display();
  delay(1000);

  // First, collect all SPIFFS filenames
  String filesToDelete[50]; // Assuming max 50 files
  int fileCount = 0;
  
  File root = SPIFFS.open("/");
  if (root && root.isDirectory()) {
    File file = root.openNextFile();
    while (file && fileCount < 50) {
      String filename = file.name();
      filesToDelete[fileCount] = filename;
      fileCount++;
      file.close();
      file = root.openNextFile();
    }
    root.close();
  }

  // Now delete all collected files
  for (int i = 0; i < fileCount; i++) {
    clearOLED();
    display.println("Deleting:");
    display.println(filesToDelete[i]);
    display.display();
    
    bool deleted = SPIFFS.remove(filesToDelete[i]);
    if (deleted) {
      display.println("Deleted");
    } else {
      display.println("Failed");
    }
    display.display();
    delay(1500);
  }

  // Also delete SD card CSV files (optional)
  clearOLED();
  display.println("Clearing SD card files...");
  display.display();
  delay(1000);

  // Reset chamber count
  chamberCount = 0;
  saveChamberCount(0);
  
  clearOLED();
  display.println("Deletion complete!");
  display.println("Files deleted: " + String(fileCount));
  display.display();
  delay(3000);
}

bool chamberFileExists(int id) {
  String path = "/ch" + String(id) + ".txt";
  return SPIFFS.exists(path);
}

// ============ SENSOR FUNCTIONS ============

float readMHZ19C() {
  // Flush any old bytes in UART
  while (mhz19.available()) {
    mhz19.read();
  }
  
  int co2 = 0;
  // Send read CO2 command
  mhz19.write(readCO2, 9);
  delay(100);

  if (mhz19.available()) {
    byte response[9];
    mhz19.readBytes(response, 9);
    if (response[0] == 0xFF && response[1] == 0x86) {
      co2 = response[2] * 256 + response[3];
    }
  }
  
  return (float)co2;
}

// Manual calibration at 400ppm
void calibrateZeroPoint() {
  digitalWrite(CALIB_PIN, LOW);
  delay(8000);  // Hold LOW > 7s
  digitalWrite(CALIB_PIN, HIGH);
  clearOLED();
  display.println("Manual zero-point calibration triggered.");
  display.display();
}

// --------------------------------------------------------------------------------------

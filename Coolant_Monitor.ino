/**************************************************************************/
/* Coolant_Monitor.ino */
/* 
/* (c) 2026 Kevin Chan
/*
/* This is a sketch that uses a capacitive water sensor (XKC-Y25-V) to monitor the coolant level in the 
/* reservoir of a vehicle, and sound an alarm if the reservior runs low, acting as a pre-emptive 
/* warning before damage may occur to the vehicle. This is especially designed for with the Ford Everest
/* in mind, as this vehicle has a known issue with the EGR cooler failing and dumping all the coolant
/* which can lead to engine damage if driven when this happens.
/*
/* This sketch is designed to issue a three-short-beep initialisation when power is first switched on,
/* after performing a self-test routine and initial check that the coolant level is fine
/* If the self-test fails at startup, a 10 sec long tone will be played, followed by the alarm
/*
/* If the alarm is triggered, an LED will flash and alarm will be sounded until the 
/* issue is fixed (or the power switched off to the circuit) 
/* 
/**************************************************************************/

// On-board LED ON state will either be HIGH (0x1) or LOW (0x1) depending on board type
// For ESP32-WROOM, ON is HIGH, whereas ESP32-C3 Super MINI, ON is LOW
// Uncomment the correct definition for your board
#define INT_LED_ON 0x0    // for ESP32-C3
#define INT_LED_OFF 0x1   // for ESP32-C3
//#define INT_LED_ON 0x1    // for ESP32-WROOM
//#define INT_LED_OFF 0x0   // for ESP32-WROOM


// Needed for USB serial debugging 
#if defined(ARDUINO_USB_CDC_ON_BOOT)
#undef ARDUINO_USB_CDC_ON_BOOT
#endif
#define ARDUINO_USB_CDC_ON_BOOT 1


/***/
/*** DEBUG CONFIGURATION ***/
/***/
//#define DEBUG // Enable debug mode - comment out in production use

#ifdef DEBUG
  #define DEBUG_PRINT(x)   Serial.print(x)
  #define DEBUG_PRINTLN(x) Serial.println(x)
#else
  #define DEBUG_PRINT(x)
  #define DEBUG_PRINTLN(x)
#endif


/***/
/*** INITIALISE CONSTANTS ***/
/***/


/* GPIO PIN for the XKC-Y25-V sensor */
const uint8_t WATER_SENSOR_GPIO_PIN = 4;

/* GPIO PIN for the External LED */
const uint8_t EXTLED_GPIO_PIN = 20;

/* GPIO PIN for the On-Board LED (GPIO8 on ESP32-C3 Super Mini) */
const uint8_t INTLED_GPIO_PIN = 8;

/* GPIO PIN for the BUZZER */
const uint8_t BUZZER_GPIO_PIN = 21;

/* Duration in milliseconds that the LED will remain ON when ERROR condition. Default is 10 sec */
const unsigned long STARTUP_ERROR_DURATION = 10000; 

/* Alarm flash/beep interval in milliseconds */
const unsigned long ALARM_INTERVAL = 200;

/* Startup beep duration in milliseconds */
const unsigned long STARTUP_BEEP_INTERVAL = 200;

/* Sensor sampling interval in milliseconds */
const unsigned long SENSOR_CHECK_INTERVAL = 600;

/* Number of consecutive readings required to confirm a change. Default is 3 */
const uint8_t SENSOR_CONFIRM_COUNT = 4;

/* Timeout interval to wait for USB serial port connection in milliseconds */
const unsigned long SERIAL_PORT_TIMEOUT = 10000;


// Include WiFi library so that we can explicitly disable the WiFi module, to save power
// Depending on the board type, cannot guarantee the WiFi module is off, even if not referenced otherwise
#include <WiFi.h> 


/***/
/*** INITIALISE STARTUP VALUES ***/
/***/

//int coolantLevel = LOW;   // intialise sensor as no water detected (LOW)
bool alarmStateTriggered = false; // set state that alarm has been triggered to off
bool alarmOutputOn = false; // set state of alarm output to off 
uint8_t lowReadings = 0;
uint8_t highReadings = 0;
unsigned long lastSensorCheck = 0;
unsigned long lastAlarmToggle = 0;



/***/
/*** FUNCTION DECLARATIONS  ***/
/***/
bool performSelfTest();
void checkCoolantLevel();
void triggerAlarm();
void setIndicators(bool state);
void startupSuccess();
void startupError();


/**************************************************************************
  SETUP
**************************************************************************/
void setup() {
  // put your setup code here, to run once:
  
  // Disables Wi-Fi to save power
  WiFi.mode(WIFI_OFF);
  WiFi.disconnect(true);  // clears previous connections and reduces background activity

  // Configure GPIO pins state as input or output as required
  pinMode (WATER_SENSOR_GPIO_PIN, INPUT_PULLDOWN);
  pinMode (INTLED_GPIO_PIN, OUTPUT);
  pinMode (EXTLED_GPIO_PIN, OUTPUT);
  pinMode (BUZZER_GPIO_PIN, OUTPUT);

  // Ensure LED and buzzer GPIO outputs are initially OFF
  setIndicators(false);
  delay(100);

  // Configure serial debugging
  #ifdef DEBUG
    Serial.end();
    delay(100);
    Serial.begin(115200);
    delay(500);
    DEBUG_PRINTLN("Coolant Level Sensor Initializing...");
    unsigned long serialStartTime = millis();
    while (!Serial && (millis() - serialStartTime < SERIAL_PORT_TIMEOUT)) {
    // required for ESP32-C3 Super Mini to get ready for access to USB serial port; wait for serial to connect (USB CDC needs this)
      delay(10);
    }
    if (Serial) {
      DEBUG_PRINTLN("USB Serial Port connected");
      Serial.flush(); // clear any buffered data
    }
    else {
      DEBUG_PRINTLN("Error connecting to USB Serial Port");
    }
  #endif
 
  // Perform startup self-test
  if (performSelfTest()) {
    DEBUG_PRINTLN("Self-Test: PASSED");
    startupSuccess();
  }
  else {
    // throw an error if the startup initialisation fails or no coolant at startup
    DEBUG_PRINTLN("Self-Test: FAILED");
    
    // Trigger startup error alarm
    startupError();
    
    // Set normal coolant alarm afterwards
    alarmStateTriggered = true;
  }

  lastSensorCheck = millis();
  lastAlarmToggle = millis();  
}


/**************************************************************************
  MAIN LOOP
**************************************************************************/

void loop() {
  // put your main code here, to run repeatedly:

  unsigned long currentMillis = millis();

  // Check coolant sensor at regular intervals
  if (currentMillis - lastSensorCheck >= SENSOR_CHECK_INTERVAL) {

    lastSensorCheck = currentMillis;

    checkCoolantLevel();

  }

  // Run alarm independently of sensor checking
  triggerAlarm();
  
}


void setIndicators(bool state) {
/*
 * This function sets the LED and Buzzer GPIO pins to either ON or OFF, depending on the state passed to it.
 * If TRUE is passed, the pins will be set to ON
 * If FALSE is passed, the pins will be set to OFF
 * @return TRUE if coolant level is fine, FALSE if coolant is low (and therefore should trigger alarm)
 *  
*/

  digitalWrite(INTLED_GPIO_PIN,
               state ? INT_LED_ON : INT_LED_OFF);

  digitalWrite(EXTLED_GPIO_PIN,
               state ? HIGH : LOW);

  digitalWrite(BUZZER_GPIO_PIN,
               state ? HIGH : LOW);
}

void checkCoolantLevel () {
/*
 * This function performs a point-in-time check of the coolant level from the sensor
 *  
*/
  int coolantLevel = digitalRead(WATER_SENSOR_GPIO_PIN);  // read current coolant level from sensor

  // print every individual sensor reading in DEBUG mode
  DEBUG_PRINT("Coolant level: ");
  DEBUG_PRINTLN(coolantLevel == HIGH ? "OK" : "LOW");

  if (coolantLevel == HIGH) {
    // coolant detected OK
    lowReadings = 0;

    if (highReadings < SENSOR_CONFIRM_COUNT) {
      highReadings++;
    }

    // If alarm has been previously triggered, reset to OK state
    if (highReadings >= SENSOR_CONFIRM_COUNT) {
      if (alarmStateTriggered) {
        DEBUG_PRINTLN("Coolant Level restored - Alarm cleared");
      }
    alarmStateTriggered = false; // reset triggered state
    }
  }

  else {
    // Coolant level is LOW
    highReadings = 0;

    if (lowReadings < SENSOR_CONFIRM_COUNT) {
      lowReadings++;
    }

    // Confirm low coolant condition
    if (lowReadings >= SENSOR_CONFIRM_COUNT) {
      if (!alarmStateTriggered) {
        DEBUG_PRINTLN("WARNING: Coolant level LOW!");
      }
      alarmStateTriggered = true; // set state to alarm triggered
    }

  }
  
} 


void startupSuccess() {
/*
 * This function gives three short beeps/LED flashes to signal all is OK 
*/  
  DEBUG_PRINTLN("Startup: System OK");

  // Three short confirmation beeps
  for (uint8_t count = 0; count < 3; count++) {

    setIndicators(true);
    delay(STARTUP_BEEP_INTERVAL);

    setIndicators(false);
    delay(STARTUP_BEEP_INTERVAL);

  }
}

void startupError() {
/*
 * This function lets of a long beep/LED flash to signal initial startup error 
*/ 
   DEBUG_PRINTLN("STARTUP ERROR: Coolant level LOW!");

  // Activate LEDs and buzzer
  setIndicators(true);

  // Maintain error indication for 10 seconds
  delay(STARTUP_ERROR_DURATION);

  // Turn off LEDs and buzzer
  setIndicators(false);

  DEBUG_PRINTLN("Startup error indication completed");
}


bool performSelfTest () {
/*
 * This function performs a point-in-time check of the coolant level from the sensor at initial startup
 * If the coolant level is fine, the self-test will emit 3 short beeps and 3 quick LED flashes indicating OK
 * If the coolant level is not fine, the self-test will emit a long beep and one long LED flash indicating ERROR
 *
 * @return TRUE if self-test returns fine, FALSE if self-test fails
 *  
*/
  DEBUG_PRINTLN("Self-Test: Initialization");

  //// Take three readings to confirm coolant level
  for (uint8_t count = 0; count < SENSOR_CONFIRM_COUNT; count++) {

    int sensorReading = digitalRead(WATER_SENSOR_GPIO_PIN);

    DEBUG_PRINT("Sensor Reading: ");
    DEBUG_PRINTLN(sensorReading);

    if (sensorReading != HIGH) {
      return false;
    }

    delay(SENSOR_CHECK_INTERVAL);
  }

  return true;
}


void triggerAlarm() {
/*
 * This function performs the actions when the alarm has been triggered, which are the buzzes and LED flashes
 *  
*/
  unsigned long currentMillis = millis();

  if (alarmStateTriggered) {
    // Toggle alarm output at regular intervals
    if (currentMillis - lastAlarmToggle >= ALARM_INTERVAL) {
      lastAlarmToggle = currentMillis;
      alarmOutputOn = !alarmOutputOn;
      setIndicators(alarmOutputOn);
    }
  }

  else {
    // Ensure all alarm outputs are OFF
    if (alarmOutputOn) {
      alarmOutputOn = false;
      setIndicators(false);
    }
  }

}
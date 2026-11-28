/**************************************************************************/
/* Coolant_Monitor.ino */
/* 
/* (c) 2025 Kevin Chan
/*
/* This is a sketch that uses a capacitive water sensor (XKC-Y25-V) to monitor the coolant level in the 
/* reservoir of a vehicle, and sound an alarm if the reservior runs low, acting as a pre-emptive 
/* warning before damage may occur to the vehicle. This is especially designed for with the Ford Everest
/* in mind, as this vehicle has a known issue with the EGR cooler failing and dumping all the coolant
/* which can lead to engine damage if driven when this happens.
/*
/* This sketch is designed to issue a three-short-beep initialisation when power is first switched on,
/* after performing a self-test routine and initial check that the coolant level is fine
/*
/* If the alarm is triggered, an LED will flash and alarm will be sounded until the 
/* issue is fixed (or the power switched off to the circuit) 
/* 
/**************************************************************************/

// On-board LED ON state will either be HIGH (0x1) or LOW (0x1) depending on board type
// For ESP32-WROOM, ON is HIGH, whereas ESP32-C3 Super MINI, ON is LOW
// Uncomment the correct definition for your board
#define LED_ON 0x0    // for ESP32-C3
#define LED_OFF 0x1   // for ESP32-C3
//#define LED_ON 0x1    // for ESP32-WROOM
//#define LED_OFF 0x0   // for ESP32-WROOM


// Needed for USB serial debugging 
#if defined(ARDUINO_USB_CDC_ON_BOOT)
#undef ARDUINO_USB_CDC_ON_BOOT
#endif
#define ARDUINO_USB_CDC_ON_BOOT 1

/***/
/*** INITIALISE CONSTANTS ***/
/***/

#define DEBUG // Enable debug mode - comment out in production use

/* GPIO PIN for the XKC-Y25-V sensor */
const uint8_t WATER_SENSOR_GPIO_PIN = 4;

/* GPIO PIN for the External LED */
const uint8_t EXTLED_GPIO_PIN = 20;

/* GPIO PIN for the On-Board LED (GPIO8 on ESP32-C3 Super Mini) */
const uint8_t INTLED_GPIO_PIN = 8;

/* GPIO PIN for the BUZZER */
const uint8_t BUZZER_GPIO_PIN = 21;

/* Duration in milliseconds to sleep between looping */
const unsigned long SLEEP_DELAY_MILLISECONDS = 500; 

/* Duration in milliseconds that the LED will flash when alarm is triggered */
const unsigned long LED_FLASH_INTERVAL_MILLISECONDS = 200; 

/* Duration in milliseconds that the LED will remain ON when ERROR condition. Default is 10 sec */
const unsigned long LED_ERROR_DELAY_MILLISECONDS = 10000; 

// Include WiFi library so that we can explicitly disable the WiFi module, to save power
// Depending on the board type, cannot guarantee the WiFi module is off, even if not referenced otherwise
#include <WiFi.h> 


/***/
/*** INITIALISE STARTUP VALUES ***/
/***/

int coolantLevel = LOW;   // intialise sensor as no water detected (LOW)
bool alarmStateTriggered = false; // set alarm state to off

void setup() {
  // put your setup code here, to run once:
  
  // Disables Wi-Fi to save power
  WiFi.mode(WIFI_OFF);
  WiFi.disconnect(true);  // clears previous connections and reduces background activity

  // Sets GPIO pins state as input or output as required
  pinMode (WATER_SENSOR_GPIO_PIN, INPUT_PULLDOWN);
  pinMode (INTLED_GPIO_PIN, OUTPUT);
  pinMode (EXTLED_GPIO_PIN, OUTPUT);
  pinMode (BUZZER_GPIO_PIN, OUTPUT);
  // Ensure all output pins start as LOW or LED_OFF as required
  digitalWrite(INTLED_GPIO_PIN, LED_OFF);
  digitalWrite(EXTLED_GPIO_PIN, LED_OFF);
  digitalWrite(BUZZER_GPIO_PIN, LOW);
  delay(100);

  #ifdef DEBUG
    // Configure serial port
    Serial.end();
    delay(100);
    Serial.begin(115200);
    while (!Serial) {   // for ESP32-C3 Super Mini
      ; // wait for serial to connect (USB CDC needs this)
    }
    Serial.flush(); // clear any buffered data
    Serial.println("Coolant Level Sensor Initializing...");
  #endif

  if (performSelfTest() == false) {
    // throw an error if the startup initialisation fails or no coolant at startup
    delay (LED_ERROR_DELAY_MILLISECONDS);
    triggerAlarm();
  }
  
}

void loop() {
  // put your main code here, to run repeatedly:
  
  delay (SLEEP_DELAY_MILLISECONDS);
  if (checkCoolantLevel() == false) {
    triggerAlarm();
  }

  delay (SLEEP_DELAY_MILLISECONDS); 

}

bool checkCoolantLevel () {
/*
 * This function performs a point-in-time check of the coolant level from the sensor
 * @return TRUE if coolant level is fine, FALSE if coolant is low (and therefore should trigger alarm)
 *  
*/
  coolantLevel = digitalRead(WATER_SENSOR_GPIO_PIN);  // read current coolant level from sensor

  if (coolantLevel == HIGH) {           // coolant detected OK
    #ifdef DEBUG
      Serial.println("Coolant level OK");
    #endif

    alarmStateTriggered = false;
    return true;    
  }
  else if (coolantLevel == LOW) {       // coolant level LOW
    #ifdef DEBUG
      Serial.println("Coolant level LOW");
    #endif

    alarmStateTriggered = true;
    return false;
  }
  else {                                // ERROR condition
    #ifdef DEBUG
      Serial.println("Error reading Coolant Level");
    #endif
  
    return false;
  }
  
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
  #ifdef DEBUG
    Serial.println("Self-Test: Initialization");
    Serial.print("Coolant Level Pin: ");
    Serial.println(coolantLevel);
  #endif

  if (checkCoolantLevel() == true) {
    // coolant level is OK
    // Blink LED and sound buzzer 3 times if all is OK
    for (int count = 0; count < 3; ++count) {
      digitalWrite(INTLED_GPIO_PIN, LED_ON);
      digitalWrite(EXTLED_GPIO_PIN, LED_ON);
      digitalWrite(BUZZER_GPIO_PIN, HIGH);
      delay(LED_FLASH_INTERVAL_MILLISECONDS);
      digitalWrite(INTLED_GPIO_PIN, LED_OFF);
      digitalWrite(EXTLED_GPIO_PIN, LED_OFF);
      digitalWrite(BUZZER_GPIO_PIN, LOW);
      delay(LED_FLASH_INTERVAL_MILLISECONDS);
    }
    return true;
  }
  else {
    // error checking coolant or level is LOW
    #ifdef DEBUG
      Serial.println("Self-Test: Failed");
    #endif

    // Blink LED and sound buzzer one long beep and flash indicting ERROR
    digitalWrite(INTLED_GPIO_PIN, LED_ON);
    digitalWrite(EXTLED_GPIO_PIN, LED_ON);
    digitalWrite(BUZZER_GPIO_PIN, HIGH);
    delay(LED_ERROR_DELAY_MILLISECONDS);
    digitalWrite(INTLED_GPIO_PIN, LED_OFF);
    digitalWrite(EXTLED_GPIO_PIN, LED_OFF);
    digitalWrite(BUZZER_GPIO_PIN, LOW);
    return false;
  }
}

void triggerAlarm() {
  alarmStateTriggered = true;

  // Blink LED and sound buzzer indicating ALARM
  digitalWrite(INTLED_GPIO_PIN, LED_ON);
  digitalWrite(EXTLED_GPIO_PIN, LED_ON);
  digitalWrite(BUZZER_GPIO_PIN, HIGH);
  delay(LED_FLASH_INTERVAL_MILLISECONDS);
  digitalWrite(INTLED_GPIO_PIN, LED_OFF);
  digitalWrite(EXTLED_GPIO_PIN, LED_OFF);
  digitalWrite(BUZZER_GPIO_PIN, LOW);
  delay(LED_FLASH_INTERVAL_MILLISECONDS);  
}
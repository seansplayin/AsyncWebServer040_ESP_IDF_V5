#ifndef CONFIG_H
#define CONFIG_H
#include <RTClib.h>
#include <Arduino.h>
#include <FreeRTOS.h>
#include <semphr.h>

// Define mutex handles as extern to be accessible in other files
extern SemaphoreHandle_t pumpStateMutex;
extern SemaphoreHandle_t temperatureMutex;
extern SemaphoreHandle_t fileSystemMutex;

// Ethernet adapter (W5500) pin configurations
const int W5500_MOSI = 11;
const int W5500_MISO = 13;
const int W5500_SCK = 12;
const int W5500_SS = 10;
const int W5500_INT = 4;

// RTC DS3231 Pins
const int pinSDA = 40;
const int pinSCL = 41;
const int sqwPin = 42; 

// ***** Heating Call Input Pins *****
const int FURNACE_HEATING_PIN = 48;
const int DHW_HEATING_PIN     = 36;
const int ONE_WIRE_BUS_1 = 20; // 1 One Wire Bus for DS18B20 Temperature Sensors
const int ONE_WIRE_BUS_2 = 21; // 14 One Wire Bus 2 for DS18B20 Temperature Sensors

//Adafruit_MAX31865(5, 19, 45, 18);
#define MAX31865_CS_PIN    5   // spi Cable Select
#define MAX31865_DO_PIN    19  // spi MISO/SDO (Serial Data Out)
#define MAX31865_DI_PIN    45  // spi MOSI/SDI (Serial Data In)
#define MAX31865_CLK_PIN   18  // spi Clock

// Pump state variables
#define PUMP_OFF 0
#define PUMP_ON 1
#define PUMP_AUTO 2

// Pump declarations
extern int pumpModes[10]; // Mode of each pump
extern int pumpStates[10]; // State of each pump
const int numPumps = 10;

// GPIO Pins for Pumps/Relays
const int PANEL_LEAD_PUMP_RELAY = 6;
const int PANEL_LAG_PUMP_RELAY  = 7;
const int HEAT_TAPE_RELAY       = 14;
const int CIRC_PUMP_RELAY       = 15;
const int DHW_PUMP_RELAY        = 16;
const int STORAGE_HEAT_RELAY    = 17;
const int BOILER_CIRC_RELAY     = 47;
const int RECIRC_VALVE_RELAY    = 35;
const int Pump_9_Unused_Relay   = 38;
const int Pump_10_Unused_Relay  = 39;

// Pump/Relay pin definitions
const int pumpPins[10] = {
PANEL_LEAD_PUMP_RELAY,  // Pump 0
PANEL_LAG_PUMP_RELAY,   // Pump 1
HEAT_TAPE_RELAY,        // Pump 2
CIRC_PUMP_RELAY,        // Pump 3
DHW_PUMP_RELAY,         // Pump 4
STORAGE_HEAT_RELAY,     // Pump 5
BOILER_CIRC_RELAY,      // Pump 6
RECIRC_VALVE_RELAY,     // Pump 7
Pump_9_Unused_Relay,    // Pump 8
Pump_10_Unused_Relay    // Pump 9
};

// Operating Parameters for circulation pumps
#define PanelOnDifferential     30.0f
#define PanelLowDifferential    15.0f
#define PanelOffDifferential    3.0f
#define panelTminimum           125.0f
#define StorageHeatingLimit     130.0f
#define Circ_Pump_On            -100.0f  // 5.0f
#define Circ_Pump_Off           -200.0f  // 2.0f
#define Heat_Tape_On            35.0f
#define Heat_Tape_Off           45.0f
#define Boiler_Circ_On          106.0f
#define Boiler_Circ_Off         110.0f

// ***** Rate Limiting Interval *****
const unsigned long LEAD_RELAY_CHANGE_INTERVAL = 1000; // 1 second
const unsigned long LAG_RELAY_CHANGE_INTERVAL = 5000; // 5 second
const unsigned long HEAT_TAPE_RELAY_CHANGE_INTERVAL = 1000; // 1 second
const unsigned long CIRC_RELAY_CHANGE_INTERVAL = 1000; // 1 second
const unsigned long BOILER_RELAY_CHANGE_INTERVAL = 1000; // 1 second
const unsigned long RECIRC_RELAY_CHANGE_INTERVAL = 1000; // 1 second
const unsigned long DHW_RELAY_CHANGE_INTERVAL = 1000; // 1 second
const unsigned long HEATING_RELAY_CHANGE_INTERVAL = 1000; // 1 second
#endif // CONFIG_H


//  https://docs.espressif.com/projects/esp-idf/en/latest/esp32s3/_images/ESP32-S3_DevKitC-1_pinlayout_v1.1.jpg
//                                                   ESP32-S3-DevkitC-1
//                                                ________________________    
//                                      3V3----3V3____ESP32-S3-WROOM-1____G---GND
//                                      3V3----3V3________________________TX--GPIO43
//                                      RST----RST________________________RX--GPIO44
//                  W5500_INT_PIN = 4   GPIO4----4________________________1---GPIO1    
//                MAX31865_CS_PIN = 5   GPIO5----5________________________2---GPIO2    
//          Pump_1_LEAD_RELAY_PIN = 6   GPIO6----6________________________42--GPIO42   RTC DS3231 sqwPin = 42
//          Pump_2_LAD_RELAY_PIN =  7   GPIO7----7________________________41--GPIO41   RTC DS3231 pinSCL = 41
//   Pump_4_CIRC_PUMP_RELAY_PIN =  15   GPIO15--15________________________40--GPIO40   RTC DS3231 pinSDA = 40
//    Pump_5_DHW_PUMP_RELAY_PIN =  16   GPIO16--16________________________39--GPIO39   PUMP_10_Unused_RELAY
//Pump_6_STORAGE_HEAT_RELAY_PIN =  17   GPIO17--17________________________38--GPIO38   PUMP_9_Unused_RELAY
//              MAX31865_CLK_PIN = 18   GPIO18--18________________________37--GPIO37   
//                                      GPIO8----8________________________36--GPIO36   DHW_HEATING_PIN = 36
//                                      GPIO3----3________________________35--GPIO35   PUMP_8_RECIRC_VALVE = 35
//                                      GPIO46--46________________________0---GPIO0    
//                                      GPIO9----9________________________45--GPIO45   MAX31865_SDO_MISO_PIN = 45
//                W5500_SS_PIN   = 10   GPIO10--10________________________48--GPIO48   FURANCE_HEATING_PIN = 48
//                W5500_MOSI_PIN = 11   GPIO11--11________________________47--GPIO47   Pump_7_BOILER_CIRC_RELAY_PIN = 47
//                 W5500_SCK_PIN = 12   GPIO12--12________________________21--GPIO21   ONE_WIRE_BUS_2 = 21
//                W5500_MISO_PIN = 13   GPIO13--13________________________20--GPIO20   ONE_WIRE_BUS = 20
//   Pump_3__HEAT_TAPE_RELAY_PIN = 14   GPIO14--14________________________19--GPIO19   MAX31865_SDI_MOSI_PIN = 19
//                                         5V0--5V________________________G---GND
//                                          GND--G________________________G---GND
//                                                    UART       USB

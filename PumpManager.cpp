#include "PumpManager.h"
#include "Config.h"
#include "Logging.h"
#include "WebServerManager.h"
#include "TemperatureControl.h"
#include "SerialPrint.h"
#include <Arduino.h>
#include <FreeRTOS.h>
#include <semphr.h>
#include <Ticker.h>
#include "esp_task_wdt.h"
#include "RTCManager.h"

bool previousDHWCallStatus = false;
bool previousHeatingCallStatus = false;

// WebSocket object is accessible for active heating call on webpage
extern AsyncWebSocket ws;

// Define pump names
const char* pumpNames[NUM_PUMPS] = {
    "Lead Pump",
    "Lag Pump",
    "Heat Tape",
    "Circulation Pump",
    "DHW Pump",
    "Storage Heating Pump",
    "Boiler Circ Pump",
    "Recirculation Valve",
    "Unused",
    "Unused"
};

// Declarations for state tracking
int previousPumpStates[10];
int previousPumpModes[10];
unsigned long lastBroadcastTime = 0;
const unsigned long broadcastInterval = 10000; // 10 seconds

String serialMessage = "";  // Define the global serial message variable
Ticker broadcastPumpTicker; // Ticker for periodic pump state broadcasting
Ticker pumpOffTicker;       // Ticker to handle the 10-minute timeout

// Pump Modes and States
int pumpModes[10] = {PUMP_AUTO, PUMP_AUTO, PUMP_AUTO, PUMP_AUTO, PUMP_AUTO, PUMP_AUTO, PUMP_AUTO, PUMP_AUTO, PUMP_AUTO, PUMP_AUTO};
int pumpStates[10] = {PUMP_OFF, PUMP_OFF, PUMP_OFF, PUMP_OFF, PUMP_OFF, PUMP_OFF, PUMP_OFF, PUMP_OFF, PUMP_OFF, PUMP_OFF};

bool pumpOnStateHigh[10] = {false, false, false, false, false, false, false, false, false, false};
bool pumpOffStateHigh[10] = {true, true, true, true, true, true, true, true, true, true};

// External Variables
extern int state_panel_lead;
extern int state_panel_lag;
extern int state_dhw;
extern int state_heat;
extern int state_circ;
extern int state_heat_tape;
extern int state_boiler_circ;
extern int state_recirc_valve;

// Temperature Delta Calculations
#define CollectorTemperatureRise ((CreturnT) - (CSupplyT))
#define DhwTemperatureDrop ((DhwSupplyT) - (DhwReturnT))
#define HeatingTemperatureDrop ((HeatingSupplyT) - (HeatingReturnT))
#define CirculationTemperatureDrop ((supplyT) - (CircReturnT)) 

// Alarm State Values
#define ALARM_OFF   0
#define ALARM_HOT  2
int ALARM = ALARM_OFF;  
String alarmMessage1 = "600 Gallon Storage Tank is Over Temperature";
 

// Relay States Enumeration
enum RelayState { OFF, ON };
RelayState panelLeadPumpState    = OFF;
RelayState panelLagPumpState     = OFF;
RelayState dhwPumpState          = OFF;
RelayState storageHeatState      = OFF;
RelayState circPumpState         = OFF;
RelayState heatTapeState         = OFF;
RelayState boilerCircState       = OFF;
RelayState recircValveState      = OFF;

// Timestamp Variables for Rate Limiting
unsigned long lastBoilerCircChangeTime    = 0;
unsigned long lastRecircValveChangeTime   = 0;
unsigned long lastPanelLeadPumpChangeTime = 0;
unsigned long lastPanelLagPumpChangeTime  = 0;
unsigned long lastDhwPumpChangeTime       = 0;
unsigned long lastStorageHeatChangeTime   = 0;
unsigned long lastCircPumpChangeTime      = 0;
unsigned long lastHeatTapeChangeTime      = 0;

// External Mutex Handles
extern SemaphoreHandle_t pumpStateMutex;
extern SemaphoreHandle_t temperatureMutex;

// Function to check if any pump state or mode has changed since the last broadcast
bool anyPumpStateChanged() {
    bool hasChanged = false;

    for (int i = 0; i < 10; i++) {
        if (pumpStates[i] != previousPumpStates[i] || pumpModes[i] != previousPumpModes[i]) {
            hasChanged = true;
            // Update previous states to current states
            previousPumpStates[i] = pumpStates[i];
            previousPumpModes[i] = pumpModes[i];
        }
    }
    return hasChanged;
}

// Function Prototypes
void PrintPumpStates();
void turnPumpsBackToAuto();
void turnOnAllPumpsFor10Minutes();
void setupPumpBroadcasting();
void broadcastPumpState(int pumpIndex);
void setPumpState(int pumpIndex, int state);
void togglePumpState(int pumpIndex);
void applyPumpMode(int pumpIndex);
void initializePumps();
void controlPanelLeadPump();
void controlPanelLagPump();
void controlHeatTape();
void controlCirculationPump();
void controlDHWPump();
void controlStorageHeatPump();
void controlBoilerCirculatorPump();
void controlRecirculationValve();
void PumpControl();

void sendHeatingCallStatus(bool dhwCallActive, bool heatingCallActive) {
    // Determine the status strings
    String dhwStatus = dhwCallActive ? "ACTIVE" : "INACTIVE";
    String heatingStatus = heatingCallActive ? "ACTIVE" : "INACTIVE";

    // Construct the message
    String heatingCallData = "HeatingCalls:";
    heatingCallData += "DHW:" + dhwStatus + ",";
    heatingCallData += "Heating:" + heatingStatus;

    // Send the message to all connected WebSocket clients
    ws.textAll(heatingCallData);
}




void setPumpMode(int pumpIndex, int mode) {
    // Validate pumpIndex
    if (pumpIndex < 0 || pumpIndex >= 10) {
        Serial.println("Invalid pump index in setPumpMode.");
        return;
    }

    // Acquire the pumpStateMutex before modifying pumpModes
    if (xSemaphoreTake(pumpStateMutex, portMAX_DELAY)) {
        pumpModes[pumpIndex] = mode;
        Serial.println("Pump " + String(pumpIndex + 1) + " mode set to " + 
                       (mode == PUMP_AUTO ? "AUTO" : (mode == PUMP_ON ? "ON" : "OFF")));
        
        // Apply the mode immediately if not in AUTO
        if (mode == PUMP_ON) {
            setPumpState(pumpIndex, PUMP_ON);
        } else if (mode == PUMP_OFF) {
            setPumpState(pumpIndex, PUMP_OFF);
        }
        // If mode is AUTO, the PumpControl function will handle it
        
        xSemaphoreGive(pumpStateMutex);
    } else {
        Serial.println("Failed to take pumpStateMutex in setPumpMode.");
    }
}

// ***** PrintPumpStates Function *****
void PrintPumpStates() {
    serialMessage = ""; // Reset the serial message
    for (int i = 0; i < 10; i++) {
        String pumpState = (pumpStates[i] == PUMP_ON) ? "on" : "off";
        String pumpMode = (pumpModes[i] == PUMP_AUTO) ? "auto" :
                          (pumpModes[i] == PUMP_ON) ? "on" : "off";
        // Construct the serial message for each pump
        serialMessage += "Pump " + String(i + 1) + ". State: " + pumpState +
                         ", Mode: " + pumpMode + "\n";
    }
    // Call SerialPrint to print the serialMessage
    SerialPrint(); // Assuming SerialPrint() prints the global serialMessage
}

// ***** Function to Turn All Pumps Back to "Auto" Mode After 10 Minutes *****
void turnPumpsBackToAuto() {
    for (int i = 0; i < 10; i++) {
        setPumpMode(i, PUMP_AUTO); // Set each pump back to "Auto" mode
    }
    Serial.println("All pumps returned to Auto mode.");
}

// ***** Function to Turn All Pumps On for 10 Minutes *****
void turnOnAllPumpsFor10Minutes() {
    for (int i = 0; i < 10; i++) {
        setPumpMode(i, PUMP_ON); // Turn each pump on
    }
    Serial.println("All pumps turned on for 10 minutes.");
    // Set a timer to turn the pumps back to "Auto" mode after 10 minutes (600 seconds)
    pumpOffTicker.once(600, turnPumpsBackToAuto);
}

// ***** Setup Pump Broadcasting Function *****
void setupPumpBroadcasting() {
    // Get the current time
    unsigned long currentMillis = millis();

    // If this is the first call, initialize previous pump states
    static bool initialized = false;
    if (!initialized) {
        for (int i = 0; i < 10; i++) {
            previousPumpStates[i] = pumpStates[i];
            previousPumpModes[i] = pumpModes[i];
        }
        initialized = true;
    }

    // Check if it's time to broadcast pump states
    if (currentMillis - lastBroadcastTime >= broadcastInterval) {
        lastBroadcastTime = currentMillis;

        // Send updates if any state or mode has changed
        if (anyPumpStateChanged()) {
            broadcastPumpState(-1); // Broadcast all pump states
        }
        // Send heating call statuses
       // sendHeatingCallStatus(); // now handled in PumpControl()
    }
}



// ***** Broadcast Pump State Function *****  no longer used
void broadcastPumpState(int pumpIndex) {
    String message = "";
    if (pumpIndex == -1) {
        // Broadcast all pump states for WebSocket
        for (int i = 0; i < 10; i++) {
            String pumpState = (pumpStates[i] == PUMP_ON) ? "on" : "off";
            String pumpMode = (pumpModes[i] == PUMP_AUTO) ? "auto" :
                              (pumpModes[i] == PUMP_ON) ? "on" : "off";
            // Prepare WebSocket message
            String pumpMessage = "pump" + String(i + 1) + "State:" + pumpState +
                                 ",pump" + String(i + 1) + "Mode:" + pumpMode;
            message += pumpMessage;
            if (i < 9) message += ","; // Add comma except for the last pump
        }
        // Use the new PrintPumpStates function to handle serial printing
        PrintPumpStates();
    } else { // Broadcast specific pump state for WebSocket
        if (pumpIndex < 0 || pumpIndex >= 10) {
            // Prepare and set the serial message
            serialMessage = "Invalid pump index in broadcastPumpState.\n";
            SerialPrint(); // Print the serialMessage
            return;
        }
        String pumpState = (pumpStates[pumpIndex] == PUMP_ON) ? "on" : "off";
        String pumpMode = (pumpModes[pumpIndex] == PUMP_AUTO) ? "auto" :
                          (pumpModes[pumpIndex] == PUMP_ON) ? "on" : "off";
        String pumpMessage = "pump" + String(pumpIndex + 1) + "State:" + pumpState +
                             ",pump" + String(pumpIndex + 1) + "Mode:" + pumpMode;
        message = pumpMessage; // For a specific pump, the WebSocket message is just about that pump
        // Prepare and set the serial message for the specific pump
        serialMessage = "Pump " + String(pumpIndex + 1) + ". State: " + pumpState +
                         ", Mode: " + pumpMode + "\n";
        //SerialPrint(); // Print the serialMessage
    }
    // Send the compiled message to all WebSocket clients
    broadcastMessageOverWebSocket(message, "PumpStates");
}

// ***** Set Pump State Function *****
void setPumpState(int pumpIndex, int state) {
    int arrayIndex = pumpIndex; // Now zero-based index
    // Validate arrayIndex
    if (arrayIndex < 0 || arrayIndex >= 10) {
        Serial.println("Invalid pump index in setPumpState.");
        return;
    }

    // Determine the digital signal to write based on the relay style
    bool isActiveHigh = pumpOnStateHigh[arrayIndex];
    int signal = (state == PUMP_ON) ? (isActiveHigh ? HIGH : LOW) :
                                       (isActiveHigh ? LOW : HIGH);
    // Update the physical state of the pump
    digitalWrite(pumpPins[arrayIndex], signal);
    pumpStates[arrayIndex] = state;

    // Log the event
    String event = "Pump " + String(pumpIndex + 1) + " " +
                   (state == PUMP_ON ? "ON" : "OFF");
    Serial.println(event);

    logPumpEvent( pumpIndex, state == PUMP_ON, getCurrentTimeAtomic() );
    //logPumpEvent(pumpIndex, state == PUMP_ON ? "START" : "STOP");

    // Broadcast the new state
    broadcastPumpState(pumpIndex);
}

// ***** Toggle Pump State Function *****
void togglePumpState(int pumpIndex) {
    // Validate pumpIndex
    if (pumpIndex < 0 || pumpIndex >= 10) {
        Serial.println("Invalid pump index in togglePumpState.");
        return;
    }

    int newState;

    // Acquire the pumpStateMutex before accessing pumpStates
    if (xSemaphoreTake(pumpStateMutex, portMAX_DELAY)) {
        newState = (pumpStates[pumpIndex] == PUMP_ON) ? PUMP_OFF : PUMP_ON;
        xSemaphoreGive(pumpStateMutex);
    } else {
        Serial.println("Failed to take pumpStateMutex in togglePumpState.");
        return;
    }

    // Now call setPumpState outside the mutex to avoid deadlock
    setPumpState(pumpIndex, newState);
}

// ***** Apply Pump Mode Function *****
void applyPumpMode(int pumpIndex) {
    // Validate pumpIndex
    if (pumpIndex < 0 || pumpIndex >= 10) {
        Serial.println("Invalid pump index in applyPumpMode.");
        return;
    }

    // Acquire the pumpStateMutex before accessing pumpModes
    if (xSemaphoreTake(pumpStateMutex, portMAX_DELAY)) {
        if (pumpModes[pumpIndex] == PUMP_AUTO) {
            // In AUTO mode, the PumpControl() function will handle the pump state based on conditions
            Serial.println("Pump " + String(pumpIndex + 1) + " is set to AUTO mode.");
        } else if (pumpModes[pumpIndex] == PUMP_ON) {
            setPumpState(pumpIndex, PUMP_ON);
            Serial.println("Pump " + String(pumpIndex + 1) + " is set to ON.");
        } else if (pumpModes[pumpIndex] == PUMP_OFF) {
            setPumpState(pumpIndex, PUMP_OFF);
            Serial.println("Pump " + String(pumpIndex + 1) + " is set to OFF.");
        } else {
            Serial.println("Invalid pump mode in applyPumpMode.");
        }
        // Release the mutex after accessing pumpModes
        xSemaphoreGive(pumpStateMutex);
    } else {
        Serial.println("Failed to take pumpStateMutex in applyPumpMode.");
    }

    // Broadcasting the new mode state for the specific pump
    broadcastPumpState(pumpIndex);
}

// ***** Initialize Pumps Function *****
void initializePumps() {

  pinMode (DHW_HEATING_PIN, INPUT_PULLUP);     // Assuming active LOW
  pinMode (FURNACE_HEATING_PIN, INPUT_PULLUP); // Assuming active LOW
  
    for (int i = 0; i < 10; i++) {
        pinMode(pumpPins[i], OUTPUT);
        digitalWrite(pumpPins[i], pumpOffStateHigh[i] ? HIGH : LOW);
        pumpStates[i] = PUMP_OFF; // Explicit initialization
    }
}

/*
void ALARM() {
  if dhwT < Storage_Tank_Temp_Limit {
    ALARM == ALARM_OFF
  }
  }
  else {
    ALARM == ALARM_ON
  }
  */
// ***** Individual Pump Control Functions *****

// Note: These functions assume that both temperatureMutex and pumpStateMutex are already held by PumpControl()

void controlPanelLeadPump() {
    int pumpIndex = 0;
    int pumpNumber = pumpIndex + 1;
    static unsigned long lastChangeTime = 0;
    unsigned long currentMillis = millis();

    if (pumpModes[pumpIndex] == PUMP_ON) {  // Manual ON
        if (pumpStates[pumpIndex] == PUMP_OFF &&
            (currentMillis - lastChangeTime >= LEAD_RELAY_CHANGE_INTERVAL)) {
            setPumpState(pumpIndex, PUMP_ON);
            lastChangeTime = currentMillis;
            Serial.println("Panel Lead Pump turned ON (Manual)");
            broadcastPumpState(pumpNumber);
        }
    } else if (pumpModes[pumpIndex] == PUMP_OFF) {  // Manual OFF
        if (pumpStates[pumpIndex] == PUMP_ON &&
            (currentMillis - lastChangeTime >= LEAD_RELAY_CHANGE_INTERVAL)) {
            setPumpState(pumpIndex, PUMP_OFF);
            lastChangeTime = currentMillis;
            Serial.println("Panel Lead Pump turned OFF (Manual)");
            broadcastPumpState(pumpNumber);
        }
    } else {  // Auto Mode
        if (ALARM == ALARM_OFF) {
            if (panelT >= panelTminimum &&
                (panelT > (supplyT + PanelOnDifferential))) {  // Turn ON Pump
                if (pumpStates[pumpIndex] == PUMP_OFF &&
                    (currentMillis - lastChangeTime >= LEAD_RELAY_CHANGE_INTERVAL)) {
                    setPumpState(pumpIndex, PUMP_ON);
                    lastChangeTime = currentMillis;
                    Serial.println("Panel Lead Pump turned ON (AUTO) panelT >= panelTminimum && panelT > (supplyT + PanelOnDifferential)");
                    broadcastPumpState(pumpNumber);
                }
            } else if (panelT < (supplyT + PanelOffDifferential) ||
                       storageT >= StorageHeatingLimit) {  // Turn OFF Pump
                if (pumpStates[pumpIndex] == PUMP_ON &&
                    (currentMillis - lastChangeTime >= LEAD_RELAY_CHANGE_INTERVAL)) {
                    setPumpState(pumpIndex, PUMP_OFF);
                    lastChangeTime = currentMillis;
                    Serial.println("Panel Lead Pump turned OFF (AUTO) (panelT < (supplyT + PanelOffDifferential) || storageT >= StorageHeatingLimit)");
                    broadcastPumpState(pumpNumber);
                }
            }
        }
    }
}

void controlPanelLagPump() {
    int pumpIndex = 1;
    int pumpNumber = pumpIndex + 1;
    static unsigned long lastChangeTime = 0;
    unsigned long currentMillis = millis();

    if (pumpModes[pumpIndex] == PUMP_ON) {  // Manual ON
        if (pumpStates[pumpIndex] == PUMP_OFF &&
            (currentMillis - lastChangeTime >= LAG_RELAY_CHANGE_INTERVAL)) {
            setPumpState(pumpIndex, PUMP_ON);
            lastChangeTime = currentMillis;
            Serial.println("Panel Lag Pump turned ON (Manual)");
            broadcastPumpState(pumpNumber);
        }
    } else if (pumpModes[pumpIndex] == PUMP_OFF) {  // Manual OFF
        if (pumpStates[pumpIndex] == PUMP_ON &&
            (currentMillis - lastChangeTime >= LAG_RELAY_CHANGE_INTERVAL)) {
            setPumpState(pumpIndex, PUMP_OFF);
            lastChangeTime = currentMillis;
            Serial.println("Panel Lag Pump turned OFF (Manual)");
            broadcastPumpState(pumpNumber);
        }
    } else {  // Auto Mode
        if (CollectorTemperatureRise < PanelOnDifferential) {  // Turn OFF Pump
            if (pumpStates[pumpIndex] == PUMP_ON &&
                (currentMillis - lastChangeTime >= LAG_RELAY_CHANGE_INTERVAL)) {
                setPumpState(pumpIndex, PUMP_OFF);
                lastChangeTime = currentMillis;
                Serial.println("Panel Lag Pump turned OFF (AUTO) - Low Differential");
                broadcastPumpState(pumpNumber);
            }
        } else if (pumpStates[0] == PUMP_ON) {  // Lead pump is running; turn ON Lag pump
            if (pumpStates[pumpIndex] == PUMP_OFF &&
                (currentMillis - lastChangeTime >= LAG_RELAY_CHANGE_INTERVAL)) {
                setPumpState(pumpIndex, PUMP_ON);
                lastChangeTime = currentMillis;
                Serial.println("Panel Lag Pump turned ON (AUTO) - Sufficient Differential");
                broadcastPumpState(pumpNumber);
            }
        }
    }
}

void controlHeatTape() {
    int pumpIndex = 2;
    int pumpNumber = pumpIndex + 1;
    static unsigned long lastChangeTime = 0;
    unsigned long currentMillis = millis();

    if (pumpModes[pumpIndex] == PUMP_ON) {  // Manual ON
        if (pumpStates[pumpIndex] == PUMP_OFF &&
            (currentMillis - lastChangeTime >= HEAT_TAPE_RELAY_CHANGE_INTERVAL)) {
            setPumpState(pumpIndex, PUMP_ON);
            lastChangeTime = currentMillis;
            Serial.println("Heat Tape turned ON (Manual)");
            broadcastPumpState(pumpNumber);
        }
    } else if (pumpModes[pumpIndex] == PUMP_OFF) {  // Manual OFF
        if (pumpStates[pumpIndex] == PUMP_ON &&
            (currentMillis - lastChangeTime >= HEAT_TAPE_RELAY_CHANGE_INTERVAL)) {
            setPumpState(pumpIndex, PUMP_OFF);
            lastChangeTime = currentMillis;
            Serial.println("Heat Tape turned OFF (Manual)");
            broadcastPumpState(pumpNumber);
        }
    } else {  // Auto Mode
        if (CSupplyT <= Heat_Tape_On) {
            // Turn ON Heat Tape
            if (pumpStates[pumpIndex] == PUMP_OFF &&
                (currentMillis - lastChangeTime >= HEAT_TAPE_RELAY_CHANGE_INTERVAL)) {
                setPumpState(pumpIndex, PUMP_ON);
                lastChangeTime = currentMillis;
                Serial.println("Heat Tape turned ON (AUTO) - Supply Temp <= On Threshold");
                broadcastPumpState(pumpNumber);
            }
        } else if (CSupplyT >= Heat_Tape_Off &&
                   pumpStates[pumpIndex] == PUMP_ON &&
                   (currentMillis - lastChangeTime >= HEAT_TAPE_RELAY_CHANGE_INTERVAL)) {
            // Turn OFF Heat Tape
            setPumpState(pumpIndex, PUMP_OFF);
            lastChangeTime = currentMillis;
            Serial.println("Heat Tape turned OFF (AUTO) - Supply Temp >= Off Threshold");
            broadcastPumpState(pumpNumber);
        }
    }
}

void controlCirculationPump() {
    int pumpIndex = 3;
    int pumpNumber = pumpIndex + 1;
    static unsigned long lastChangeTime = 0;
    unsigned long currentMillis = millis();

    if (pumpModes[pumpIndex] == PUMP_ON) {  // Manual ON
        if (pumpStates[pumpIndex] == PUMP_OFF &&
            (currentMillis - lastChangeTime >= CIRC_RELAY_CHANGE_INTERVAL)) {
            setPumpState(pumpIndex, PUMP_ON);
            lastChangeTime = currentMillis;
            Serial.println("Circulation Pump turned ON (Manual)");
            broadcastPumpState(pumpNumber);
        }
    } else if (pumpModes[pumpIndex] == PUMP_OFF) {  // Manual OFF
        if (pumpStates[pumpIndex] == PUMP_ON &&
            (currentMillis - lastChangeTime >= CIRC_RELAY_CHANGE_INTERVAL)) {
            setPumpState(pumpIndex, PUMP_OFF);
            lastChangeTime = currentMillis;
            Serial.println("Circulation Pump turned OFF (Manual)");
            broadcastPumpState(pumpNumber);
        }
    } else {  // Auto Mode
        if (pumpStates[4] == PUMP_ON || pumpStates[5] == PUMP_ON) { // DHW or Storage Heating is ON
            if (pumpStates[pumpIndex] == PUMP_ON &&
                (currentMillis - lastChangeTime >= CIRC_RELAY_CHANGE_INTERVAL)) {
                setPumpState(pumpIndex, PUMP_OFF);
                lastChangeTime = currentMillis;
                Serial.println("Circulation Pump turned OFF due to Heating/DHW Call (AUTO)");
                broadcastPumpState(pumpNumber);
            }
        } else {  // Normal Circ Pump Auto Control based on temperature differential
            if (CirculationTemperatureDrop >= Circ_Pump_On) {
                if (pumpStates[pumpIndex] == PUMP_OFF &&
                    (currentMillis - lastChangeTime >= CIRC_RELAY_CHANGE_INTERVAL)) {
                    setPumpState(pumpIndex, PUMP_ON);
                    lastChangeTime = currentMillis;
                    Serial.println("Circulation Pump turned ON (AUTO) - Temp Drop >= On Threshold");
                    broadcastPumpState(pumpNumber);
                }
            } else if (CirculationTemperatureDrop <= Circ_Pump_Off) {
                if (pumpStates[pumpIndex] == PUMP_ON &&
                    (currentMillis - lastChangeTime >= CIRC_RELAY_CHANGE_INTERVAL)) {
                    setPumpState(pumpIndex, PUMP_OFF);
                    lastChangeTime = currentMillis;
                    Serial.println("Circulation Pump turned OFF (AUTO) - Temp Drop <= Off Threshold");
                    broadcastPumpState(pumpNumber);
                }
            }
        }
    }
}

void controlDHWPump() {
    int pumpIndex = 4;
    int pumpNumber = pumpIndex + 1;
    static unsigned long lastChangeTime = 0;
    unsigned long currentMillis = millis();
    int DHW_Heating_Call = digitalRead(DHW_HEATING_PIN); // LOW when active
    

    if (pumpModes[pumpIndex] == PUMP_ON) {  // Manual ON
        if (pumpStates[pumpIndex] == PUMP_OFF &&
            (currentMillis - lastChangeTime >= DHW_RELAY_CHANGE_INTERVAL)) {
            setPumpState(pumpIndex, PUMP_ON);
            lastChangeTime = currentMillis;
            Serial.println("DHW Pump turned ON (Manual)");
            broadcastPumpState(pumpNumber);
        }
    } else if (pumpModes[pumpIndex] == PUMP_OFF) {  // Manual OFF
        if (pumpStates[pumpIndex] == PUMP_ON &&
            (currentMillis - lastChangeTime >= DHW_RELAY_CHANGE_INTERVAL)) {
            setPumpState(pumpIndex, PUMP_OFF);
            lastChangeTime = currentMillis;
            Serial.println("DHW Pump turned OFF (Manual)");
            broadcastPumpState(pumpNumber);
        }
    } else {  // Auto Mode
        if (DHW_Heating_Call == LOW) {  // Turn ON Pump
            if (pumpStates[pumpIndex] == PUMP_OFF &&
                ((currentMillis - lastChangeTime >= DHW_RELAY_CHANGE_INTERVAL) || lastChangeTime == 0)) { 
                setPumpState(pumpIndex, PUMP_ON);
                lastChangeTime = currentMillis;
                Serial.println("DHW Pump turned ON (AUTO) - Heating Call Active (pin LOW)");
                broadcastPumpState(pumpNumber);
            }
        } else if (DHW_Heating_Call == HIGH &&
                   pumpStates[pumpIndex] == PUMP_ON &&
                   (currentMillis - lastChangeTime >= DHW_RELAY_CHANGE_INTERVAL)) { // Turn OFF Pump
            setPumpState(pumpIndex, PUMP_OFF);
            lastChangeTime = currentMillis;
            Serial.println("DHW Pump turned OFF (AUTO) - Heating Call Inactive (pin HIGH)");
            broadcastPumpState(pumpNumber);
        }
    }
}

void controlStorageHeatPump() {
    int pumpIndex = 5;
    int pumpNumber = pumpIndex + 1;
    static unsigned long lastChangeTime = 0;
    unsigned long currentMillis = millis();
    int Furnace_Heating_Call = digitalRead(FURNACE_HEATING_PIN); // LOW when active

    if (pumpModes[pumpIndex] == PUMP_ON) {  // Manual ON
        if (pumpStates[pumpIndex] == PUMP_OFF &&
            (currentMillis - lastChangeTime >= HEATING_RELAY_CHANGE_INTERVAL)) {
            setPumpState(pumpIndex, PUMP_ON);
            lastChangeTime = currentMillis;
            Serial.println("Storage Heat Pump turned ON (Manual)");
            broadcastPumpState(pumpNumber);
        }
    } else if (pumpModes[pumpIndex] == PUMP_OFF) { // Manual OFF
        if (pumpStates[pumpIndex] == PUMP_ON &&
            (currentMillis - lastChangeTime >= HEATING_RELAY_CHANGE_INTERVAL)) {
            setPumpState(pumpIndex, PUMP_OFF);
            lastChangeTime = currentMillis;
            Serial.println("Storage Heat Pump turned OFF (Manual)");
            broadcastPumpState(pumpNumber);
        }
    } else { // Auto Mode
        if (pumpStates[4] == PUMP_OFF) { // DHW Pump is OFF
            if (Furnace_Heating_Call == LOW) {  // Turn ON Pump
                if (pumpStates[pumpIndex] == PUMP_OFF &&
                   ((currentMillis - lastChangeTime >= HEATING_RELAY_CHANGE_INTERVAL) || lastChangeTime == 0)) { 
                    setPumpState(pumpIndex, PUMP_ON);
                    lastChangeTime = currentMillis;
                    Serial.println("Storage Heat Pump turned ON (AUTO) - Heating Call Active (pin LOW)");
                    broadcastPumpState(pumpNumber);
                }
            } else if (pumpStates[pumpIndex] == PUMP_ON &&
                       (currentMillis - lastChangeTime >= HEATING_RELAY_CHANGE_INTERVAL)) { // Turn OFF Pump
                setPumpState(pumpIndex, PUMP_OFF);
                lastChangeTime = currentMillis;
                Serial.println("Storage Heat Pump turned OFF (AUTO) - Heating Call Inactive (pin HIGH)");
                broadcastPumpState(pumpNumber);
            }
        } else { // DHW Pump is ON; ensure Storage Heat Pump is OFF
            if (pumpStates[pumpIndex] == PUMP_ON &&
                (currentMillis - lastChangeTime >= HEATING_RELAY_CHANGE_INTERVAL)) {
                setPumpState(pumpIndex, PUMP_OFF);
                lastChangeTime = currentMillis;
                Serial.println("Storage Heat Pump turned OFF due to DHW ON");
                broadcastPumpState(pumpNumber);
            }
        }
    }
}

void controlBoilerCirculatorPump() {
    int pumpIndex = 6;
    int pumpNumber = pumpIndex + 1;
    static unsigned long lastChangeTime = 0;
    unsigned long currentMillis = millis();

    // Read Heating Calls
    int DHW_Heating_Call     = digitalRead(DHW_HEATING_PIN);     // LOW when active
    int Furnace_Heating_Call = digitalRead(FURNACE_HEATING_PIN); // LOW when active
    bool heatingCallActive = (DHW_Heating_Call == LOW || Furnace_Heating_Call == LOW);

    // Check Temperature Thresholds
    bool tempBelowOnThreshold = (storageT < Boiler_Circ_On);
    bool tempAboveOffThreshold = (storageT >= Boiler_Circ_Off);

    if (pumpModes[pumpIndex] == PUMP_ON) { // Manual ON
        if (pumpStates[pumpIndex] == PUMP_OFF &&
            (currentMillis - lastChangeTime >= BOILER_RELAY_CHANGE_INTERVAL)) {
            setPumpState(pumpIndex, PUMP_ON);
            lastChangeTime = currentMillis;
            Serial.println("Boiler Circulator turned ON (Manual)");
            broadcastPumpState(pumpNumber);
        }
    } else if (pumpModes[pumpIndex] == PUMP_OFF) { // Manual OFF
        if (pumpStates[pumpIndex] == PUMP_ON &&
            (currentMillis - lastChangeTime >= BOILER_RELAY_CHANGE_INTERVAL)) {
            setPumpState(pumpIndex, PUMP_OFF);
            lastChangeTime = currentMillis;
            Serial.println("Boiler Circulator turned OFF (Manual)");
            broadcastPumpState(pumpNumber);
        }
    } else { // Auto Mode
        if (heatingCallActive && tempBelowOnThreshold) {
            // Turn ON Pump
            if (pumpStates[pumpIndex] == PUMP_OFF &&
                (currentMillis - lastChangeTime >= BOILER_RELAY_CHANGE_INTERVAL)) {
                setPumpState(pumpIndex, PUMP_ON);
                lastChangeTime = currentMillis;
                Serial.println("Boiler Circulator turned ON (AUTO) storageT < Boiler_Circ_On");
                broadcastPumpState(pumpNumber);
            }
        } else if ((!heatingCallActive || tempAboveOffThreshold) &&
                   pumpStates[pumpIndex] == PUMP_ON &&
                   (currentMillis - lastChangeTime >= BOILER_RELAY_CHANGE_INTERVAL)) {
            // Turn OFF Pump
            setPumpState(pumpIndex, PUMP_OFF);
            lastChangeTime = currentMillis;
            Serial.println("Boiler Circulator turned OFF (AUTO)");
            broadcastPumpState(pumpNumber);
        }
    }
}

void controlRecirculationValve() {
    int pumpIndex = 7;
    int pumpNumber = pumpIndex + 1;
    static unsigned long lastChangeTime = 0;
    unsigned long currentMillis = millis();

    if (pumpModes[pumpIndex] == PUMP_ON) { // Manual ON
        if (pumpStates[pumpIndex] == PUMP_OFF &&
            (currentMillis - lastChangeTime >= RECIRC_RELAY_CHANGE_INTERVAL)) {
            setPumpState(pumpIndex, PUMP_ON); // Valve Closed
            lastChangeTime = currentMillis;
            Serial.println("Recirculation Valve turned ON (Manual)");
            broadcastPumpState(pumpNumber);
        }
    } else if (pumpModes[pumpIndex] == PUMP_OFF) { // Manual OFF
        if (pumpStates[pumpIndex] == PUMP_ON &&
            (currentMillis - lastChangeTime >= RECIRC_RELAY_CHANGE_INTERVAL)) {
            setPumpState(pumpIndex, PUMP_OFF); // Valve Open
            lastChangeTime = currentMillis;
            Serial.println("Recirculation Valve turned OFF (Manual)");
            broadcastPumpState(pumpNumber);
        }
    } else { // Auto Mode
        if (pumpStates[6] == PUMP_ON && (DhwReturnT > storageT || HeatingReturnT > storageT)) {
            // Turn ON Valve (Closed)
            if (pumpStates[pumpIndex] == PUMP_OFF &&
                (currentMillis - lastChangeTime >= RECIRC_RELAY_CHANGE_INTERVAL)) {
                setPumpState(pumpIndex, PUMP_ON);
                lastChangeTime = currentMillis;
                Serial.println("Recirculation Valve turned ON (AUTO) DhwReturnT > storageT or HeatingReturnT > storageT");
                broadcastPumpState(pumpNumber);
            }
        } else { // Turn OFF Valve (Open)
            if (pumpStates[pumpIndex] == PUMP_ON &&
                (currentMillis - lastChangeTime >= RECIRC_RELAY_CHANGE_INTERVAL)) {
                setPumpState(pumpIndex, PUMP_OFF);
                lastChangeTime = currentMillis;
                Serial.println("Recirculation Valve turned OFF (AUTO)");
                broadcastPumpState(pumpNumber);
            }
        }
    }
}

// ***** Pump Control Function *****
void PumpControl() {
  // ——— 1) grab a local snapshot of the DTempAverage globals ———
  float temps[NUM_SENSORS];
  esp_task_wdt_reset();

  if (xSemaphoreTake(temperatureMutex, portMAX_DELAY)) {
    // copy out all the averages
    memcpy(temps, DTempAverage, sizeof(temps));
    xSemaphoreGive(temperatureMutex);
  } else {
    Serial.println("Failed to take temperatureMutex in PumpControl.");
    return;
  }

  // ——— 2) now serialize access to pump state ———
  esp_task_wdt_reset();
  if (!xSemaphoreTake(pumpStateMutex, portMAX_DELAY)) {
    Serial.println("Failed to take pumpStateMutex in PumpControl.");
    return;
  }

  // ——— 3) read heating calls & send if changed ———
  bool dhwCall  = (digitalRead(DHW_HEATING_PIN)     == LOW);
  bool heatCall= (digitalRead(FURNACE_HEATING_PIN) == LOW);

  if (dhwCall  != previousDHWCallStatus ||
      heatCall != previousHeatingCallStatus) {
    previousDHWCallStatus     = dhwCall;
    previousHeatingCallStatus = heatCall;
    esp_task_wdt_reset();
    sendHeatingCallStatus(dhwCall, heatCall);
  }

  // ——— 4) hand off to each controller ———
  esp_task_wdt_reset();
  controlPanelLeadPump();       // or controlPanelLeadPump(temps);
  esp_task_wdt_reset();
  controlPanelLagPump();        // or controlPanelLagPump(temps);
  esp_task_wdt_reset();
  controlHeatTape();            // or controlHeatTape(temps);
  esp_task_wdt_reset();
  controlCirculationPump();     // or controlCirculationPump(temps);
  esp_task_wdt_reset();
  controlDHWPump();             // or controlDHWPump(temps);
  esp_task_wdt_reset();
  controlStorageHeatPump();     // or controlStorageHeatPump(temps);
  esp_task_wdt_reset();
  controlBoilerCirculatorPump();// or controlBoilerCirculatorPump(temps);
  esp_task_wdt_reset();
  controlRecirculationValve();  // or controlRecirculationValve(temps);
  esp_task_wdt_reset();

  // ——— 5) release pump state lock & tickle WDT one last time ———
  xSemaphoreGive(pumpStateMutex);
  esp_task_wdt_reset();
}



/*
void PumpControl() {
    // 0) Early keep‐alive in case TaskPumpControl registered WDT at startup
    esp_task_wdt_reset();
    

    // 1) Acquire temperature mutex
    if (xSemaphoreTake(temperatureMutex, portMAX_DELAY)) {
        esp_task_wdt_reset();
        

        // 2) Acquire pump state mutex
        if (xSemaphoreTake(pumpStateMutex, portMAX_DELAY)) {
            esp_task_wdt_reset();
            

            // 3) Read the heating call pins
            int DHW_Heating_Call     = digitalRead(DHW_HEATING_PIN);         // LOW when active
            int Furnace_Heating_Call = digitalRead(FURNACE_HEATING_PIN);     // LOW when active
            esp_task_wdt_reset();
            

            bool currentDHWCallStatus     = (DHW_Heating_Call == LOW);
            bool currentHeatingCallStatus = (Furnace_Heating_Call == LOW);

            // 4) If changed, send new status
            if (currentDHWCallStatus != previousDHWCallStatus ||
                currentHeatingCallStatus != previousHeatingCallStatus) {
                previousDHWCallStatus     = currentDHWCallStatus;
                previousHeatingCallStatus = currentHeatingCallStatus;

                esp_task_wdt_reset();
                sendHeatingCallStatus(currentDHWCallStatus, currentHeatingCallStatus);
                esp_task_wdt_reset();
                
            }

            // 5) Control each pump—reset WDT around each in case they do I/O or delays
            esp_task_wdt_reset();
            controlPanelLeadPump();
            esp_task_wdt_reset();
            

            esp_task_wdt_reset();
            controlPanelLagPump();
            esp_task_wdt_reset();
            

            esp_task_wdt_reset();
            controlHeatTape();
            esp_task_wdt_reset();
            

            esp_task_wdt_reset();
            controlCirculationPump();
            esp_task_wdt_reset();
            

            esp_task_wdt_reset();
            controlDHWPump();
            esp_task_wdt_reset();
            

            esp_task_wdt_reset();
            controlStorageHeatPump();
            esp_task_wdt_reset();
            

            esp_task_wdt_reset();
            controlBoilerCirculatorPump();
            esp_task_wdt_reset();
            

            esp_task_wdt_reset();
            controlRecirculationValve();
            esp_task_wdt_reset();
            

            // 6) Release pumpStateMutex
            xSemaphoreGive(pumpStateMutex);
            esp_task_wdt_reset();
            
        } else {
            Serial.println("Failed to take pumpStateMutex in PumpControl.");
            esp_task_wdt_reset();
            
        }

        // 7) Release temperatureMutex
        xSemaphoreGive(temperatureMutex);
        esp_task_wdt_reset();
        
    } else {
        Serial.println("Failed to take temperatureMutex in PumpControl.");
        esp_task_wdt_reset();
        
    }
}
*/

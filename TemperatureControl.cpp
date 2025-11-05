#include "TemperatureControl.h"
#include "Logging.h"
#include "WebServerManager.h"
#include "PumpManager.h"
#include "Config.h"
#include "Max31865-PT1000.h" // For pt1000Current and pt1000Average
#include "DS18B20.h"         // For DTemp and DTempAverage
#include <Ticker.h>
#include <esp_task_wdt.h>



// Mutex for temperature data access
extern SemaphoreHandle_t temperatureMutex;

Ticker temperatureTicker;

// Define the temperature variables
float panelT = 0.0;           
float CSupplyT = 0.0;         
float storageT = 0.0;         
float outsideT = 0.0;         
float CircReturnT = 0.0;      
float supplyT = 0.0;          
float CreturnT = 0.0;         
float DhwSupplyT = 0.0;       
float DhwReturnT = 0.0;       
float HeatingSupplyT = 0.0;   
float HeatingReturnT = 0.0;   
float dhwT = 0.0;             
float PotHeatXinletT = 0.0;   
float PotHeatXoutletT = 0.0;  

// Previous values for change detection
float prev_pt1000Current = NAN;
float prev_pt1000Average = NAN;
float prev_DTemp[NUM_SENSORS] = {NAN};
float prev_DTempAverage[NUM_SENSORS] = {NAN};

// Previous Temperature Values for Change Detection
float prev_panelT = NAN;
float prev_CSupplyT = NAN;
float prev_storageT = NAN;
float prev_outsideT = NAN;
float prev_CircReturnT = NAN;
float prev_supplyT = NAN;
float prev_CreturnT = NAN;
float prev_DhwSupplyT = NAN;
float prev_DhwReturnT = NAN;
float prev_HeatingSupplyT = NAN;
float prev_HeatingReturnT = NAN;
float prev_dhwT = NAN;
float prev_PotHeatXinletT = NAN;
float prev_PotHeatXoutletT = NAN;

// Function to update temperature readings
void updateTemperatureReadings() {
    vTaskDelay(1);  // yields to other tasks
    // Assign averaged temperatures to respective variables
    panelT = pt1000Average;
    CSupplyT = DTempAverage[0];            // DS18B20 sensor 1
    storageT = DTempAverage[1];            // DS18B20 sensor 2
    outsideT = DTempAverage[2];            // DS18B20 sensor 3
    CircReturnT = DTempAverage[3];         // DS18B20 sensor 4
    supplyT = DTempAverage[4];             // DS18B20 sensor 5
    CreturnT = DTempAverage[5];            // DS18B20 sensor 6
    DhwSupplyT = DTempAverage[6];          // DS18B20 sensor 7
    DhwReturnT = DTempAverage[7];          // DS18B20 sensor 8
    HeatingSupplyT = DTempAverage[8];      // DS18B20 sensor 9
    HeatingReturnT = DTempAverage[9];      // DS18B20 sensor 10
    dhwT = DTempAverage[10];               // DS18B20 sensor 11
    PotHeatXinletT = DTempAverage[11];     // DS18B20 sensor 12
    PotHeatXoutletT = DTempAverage[12];    // DS18B20 sensor 13
}

// Function to broadcast temperatures with change detection
void broadcastTemperatures() {
    // Acquire the mutex before accessing temperature variables
    if (xSemaphoreTake(temperatureMutex, portMAX_DELAY)) {
        bool hasChanged = false;
        String message = "Temperatures:";
        bool first = true;

        auto appendTemperature = [&](const String& name, float current, float& previous) {
            if (current != previous) {
                if (!first) {
                    message += ",";
                }
                message += name + ":" + (isnan(current) ? "N/A" : String(current, 2));
                previous = current;
                hasChanged = true;
                first = false;
            }
        };

        // Append existing temperatures
        appendTemperature("panelT", panelT, prev_panelT);
        appendTemperature("supplyT", supplyT, prev_supplyT);
        appendTemperature("CSupplyT", CSupplyT, prev_CSupplyT);
        appendTemperature("storageT", storageT, prev_storageT);
        appendTemperature("outsideT", outsideT, prev_outsideT);
        appendTemperature("CircReturnT", CircReturnT, prev_CircReturnT);
        appendTemperature("CreturnT", CreturnT, prev_CreturnT);
        appendTemperature("DhwSupplyT", DhwSupplyT, prev_DhwSupplyT);
        appendTemperature("DhwReturnT", DhwReturnT, prev_DhwReturnT);
        appendTemperature("HeatingSupplyT", HeatingSupplyT, prev_HeatingSupplyT);
        appendTemperature("HeatingReturnT", HeatingReturnT, prev_HeatingReturnT);
        appendTemperature("dhwT", dhwT, prev_dhwT);
        appendTemperature("PotHeatXinletT", PotHeatXinletT, prev_PotHeatXinletT);
        appendTemperature("PotHeatXoutletT", PotHeatXoutletT, prev_PotHeatXoutletT);
        
        // Append PT1000 temperatures
        appendTemperature("pt1000Current", pt1000Current, prev_pt1000Current);
        appendTemperature("pt1000Average", pt1000Average, prev_pt1000Average);

        // Append DTemp1 to DTemp13
        for (int i = 0; i < NUM_SENSORS; i++) {
            String tempName = "DTemp" + String(i + 1);
            appendTemperature(tempName, DTemp[i], prev_DTemp[i]);

            tempName = "DTempAverage" + String(i + 1);
            appendTemperature(tempName, DTempAverage[i], prev_DTempAverage[i]);
        }

        if (hasChanged) {
            // Send the message via WebSocket
            broadcastMessageOverWebSocket(message, "Temperatures");
        }

        xSemaphoreGive(temperatureMutex);
    }
}

// This function gets temperatures and performs computation outside of the Mutex and then only takes Mutex to update Global Variables
void updateTemperatures() {
  // 1) take the lock for _all_ shared‐state work
  if (! xSemaphoreTake(temperatureMutex, portMAX_DELAY)) {
    Serial.println("Failed to take temperatureMutex");
    return;
  }

  // 2) tell the DS18B20s to convert (blocking vs. nonblock flag is in init)
  sensors1.requestTemperatures();
  sensors2.requestTemperatures();

  // 3) read & average the PT1000
  updatePT1000Readings();

  // 4) read & average the DS18B20s
  updateDS18B20Readings();

  // 5) now update any derived/shared variables (e.g. System Temperatures)
  updateTemperatureReadings();

  // 6) release the lock
  xSemaphoreGive(temperatureMutex);
}



/* 
// This function works but doesn't perform work in the Mutex so is not thread stable
// Function to update temperatures
void updateTemperatures() {
  // 1) trigger the DS18B20 conversions
  sensors1.requestTemperatures();
  sensors2.requestTemperatures();

  // 2) grab your snapshot of the PT1000 average under lock
  if (!xSemaphoreTake(temperatureMutex, portMAX_DELAY)) return;
  // copy whatever shared state you need…
  xSemaphoreGive(temperatureMutex);

  // 3) do the PT1000 SPI‐read + local averaging
  updatePT1000Readings();
  esp_task_wdt_reset();

  // 4) read the DS18B20 values and update your local buffers
  updateDS18B20Readings();
  
  // Update global variables
  updateTemperatureReadings();

  // 5) now push your local results back into DTempAverage[] under lock
  if (xSemaphoreTake(temperatureMutex, portMAX_DELAY)) {
    // copy local → shared
    xSemaphoreGive(temperatureMutex);
  }
}
*/

/*
// This function perfoms all work in Mutex and starves/blocks CPU for temperature updates 
void updateTemperatures() {
      // Acquire the mutex before updating temperature variables
    if (xSemaphoreTake(temperatureMutex, portMAX_DELAY)) {
        updatePT1000Readings(); // Call the PT1000 update function
        esp_task_wdt_reset();
        vTaskDelay(1);  // yields to other tasks
        updateDS18B20Readings(); // Call function to update the DS18B20 readings
        esp_task_wdt_reset();

        vTaskDelay(1);  // yields to other tasks
        updateTemperatureReadings(); // Call function to Update Temperature Variables with actual sensor readings
        // If updatePT1000Readings() and updateDS18B20Readings() modify shared variables directly,
        // they are now protected by the mutex held by updateTemperatures().
        esp_task_wdt_reset();
        vTaskDelay(1);  // yields to other tasks
        // Release the mutex after updating
        xSemaphoreGive(temperatureMutex);
    } else {
        Serial.println("Failed to take temperatureMutex in updateTemperatures.");
    }
}
*/
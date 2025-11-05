#include "TaskManager.h"
#include "FileSystemManager.h"
#include "FirstWebpage.h"
#include "Logging.h"
#include "NetworkManager.h"
#include "PumpManager.h"
#include "RTCManager.h"
#include "SecondWebpage.h"
#include "TemperatureControl.h"
#include "TimeSync.h"
#include "WebServerManager.h"
#include "Max31865-PT1000.h"
#include <LittleFS.h>
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <esp_task_wdt.h>   
#include "DS18B20.h"
#include "SerialPrint.h"
#include "Config.h"
#include "esp_timer.h"
#include <freertos/queue.h>

QueueHandle_t logQueue = nullptr;

// Define the mutex handles
SemaphoreHandle_t pumpStateMutex = NULL;
SemaphoreHandle_t temperatureMutex = NULL;
SemaphoreHandle_t fileSystemMutex = NULL;

// Define flag variables
bool flagZeroLengthTime = false;
bool flagZeroLengthPumpState = false;
bool flagZeroLengthTemperatures = false;

// Declare the flag as extern
extern volatile bool needToUpdatePumpRuntimes;

// Task handles for synchronization (add new handles as needed)
TaskHandle_t thSetupRTC = NULL;
TaskHandle_t thSetupNetwork = NULL;
TaskHandle_t thInitNTP = NULL;
TaskHandle_t thInitFileSystem = NULL;
TaskHandle_t thInitPumps = NULL;
TaskHandle_t thUpdateTemperatures = NULL;  
TaskHandle_t thPumpControl = NULL;
TaskHandle_t thsetupPumpBroadcasting = NULL;
TaskHandle_t thStartServer = NULL;
TaskHandle_t thSetupFirstPage = NULL;
TaskHandle_t thSetupSecondPage = NULL;
TaskHandle_t threfreshCurrentTime = NULL;
TaskHandle_t thSetupLogDataRoute = NULL;
TaskHandle_t thcheckTimeAndAct = NULL;
TaskHandle_t thcheckAndSyncTime = NULL;
TaskHandle_t thSerialPrint = NULL; 
TaskHandle_t thbroadcastTemperatures = NULL;
TaskHandle_t thmonitorStacks = NULL; 
TaskHandle_t thlogZeroLengthMessages = NULL;
TaskHandle_t thUpdatePumpRuntimes = NULL;
TaskHandle_t thPrintCpuStats = NULL;


// Function to monitor stack usage of tasks
// Function to monitor stack usage of tasks (as previously updated)
void monitorStacks() {
struct TaskInfo {
const char* taskName;
TaskHandle_t taskHandle;
UBaseType_t allocatedStack;
};
TaskInfo tasks[] = {
{"SetupRTC", thSetupRTC, 4096},
{"SetupNetwork", thSetupNetwork, 16384},
{"InitNTP", thInitNTP, 8192},
{"InitFileSystem", thInitFileSystem, 4096},
{"InitPumps", thInitPumps, 4096},
{"UpdateTemperatures", thUpdateTemperatures, 4096},
{"PumpControl", thPumpControl, 4096},
{"setupPumpBroadcasting", thsetupPumpBroadcasting, 4096},
{"StartServer", thStartServer, 4096},
{"SetupFirstPage", thSetupFirstPage, 8192},
{"SetupSecondPage", thSetupSecondPage, 8192},
{"refreshCurrentTime", threfreshCurrentTime, 8192},
{"SetupLogDataRoute", thSetupLogDataRoute, 4096},
{"checkTimeAndAct", thcheckTimeAndAct, 4096},
{"checkAndSyncTime", thcheckAndSyncTime, 4096},
{"SerialPrint", thSerialPrint, 4096},
{"broadcastTemperatures", thbroadcastTemperatures, 4096},
{"monitorStacks", thmonitorStacks, 4096},
{"logZeroLengthMessages", thlogZeroLengthMessages, 4096},
{"UpdatePumpRuntimes", thUpdatePumpRuntimes, 8192},
{"PrintCpuStats", thPrintCpuStats, 2048}
};

const int numTasks = sizeof(tasks) / sizeof(TaskInfo);
for(int i = 0; i < numTasks; i++) {
UBaseType_t highWaterMark = uxTaskGetStackHighWaterMark(tasks[i].taskHandle);
UBaseType_t usedStack = tasks[i].allocatedStack - highWaterMark;
float usagePercent = ((float)usedStack / tasks[i].allocatedStack) * 100.0;
String message = "Task " + String(tasks[i].taskName) + " Allocated " + 
String(tasks[i].allocatedStack) + " and is using " + 
String(usedStack) + " (" + String(usagePercent, 2) + "%)";
Serial.println(message); // Or use SerialPrint(message) if modified
}
// Print two empty lines for readability
Serial.println();
Serial.println();
}


// Function to log zero-length messages
void logZeroLengthMessages() {
if (flagZeroLengthTime) {
Serial.println("[Error] Time WebSocket attempted to send a zero-length message.");
flagZeroLengthTime = false; // Reset flag after logging
}
if (flagZeroLengthPumpState) {
Serial.println("[Error] Pump State WebSocket attempted to send a zero-length message.");
flagZeroLengthPumpState = false; // Reset flag after logging
}
if (flagZeroLengthTemperatures) {
Serial.println("[Error] Temperatures WebSocket attempted to send a zero-length message.");
flagZeroLengthTemperatures = false; // Reset flag after logging
}}

void TaskSetupRTC(void *pvParameters) {
setupRTC();  // Initialize the RTC
xTaskNotifyGive(thSetupNetwork);  // Notify the next task
vTaskSuspend(NULL);  // Suspend this task indefinitely
}

void TaskSetupNetwork(void *pvParameters) {
  esp_task_wdt_add(NULL);
  ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
  esp_task_wdt_reset();
  setupNetwork();   // this may take a second or two
  esp_task_wdt_reset();
  xTaskNotifyGive(thInitNTP);
  esp_task_wdt_delete(NULL);
  vTaskSuspend(NULL);
}

void TaskInitNTP(void *pvParameters) {
  esp_task_wdt_add(NULL);
  ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
  esp_task_wdt_reset();
  esp_task_wdt_delete(NULL);
  initNTP();    
  xTaskNotifyGive(thInitFileSystem);
  vTaskSuspend(NULL);
}

void TaskInitFileSystem(void *pvParameters) {
ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
initializeFileSystem();
closeAllOpenPumpLogs();      // append “STOP …” for pump1–pump10
xTaskNotifyGive(thInitPumps);
vTaskSuspend(NULL);
}

void TaskInitPumps(void *pvParameters) {
ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
initializePumps();
xTaskNotifyGive(thStartServer);
vTaskSuspend(NULL);
}

void TaskUpdateTemperatures(void *pvParameters) {
    esp_task_wdt_add(NULL);
    for (;;) {
        updateTemperatures();      // your temperature reads
        esp_task_wdt_reset();      // feed the WDT after each batch
        vTaskDelay(pdMS_TO_TICKS(5000));
    }
}

// task called to determine if pumps in auto mode cycle on | off   
void TaskPumpControl(void *pvParameters) {
    esp_task_wdt_add(NULL);
    
    TickType_t xLastWakeTime = xTaskGetTickCount();
    
    for (;;) {
        esp_task_wdt_reset();
        
        vTaskDelayUntil(&xLastWakeTime, pdMS_TO_TICKS(1000));
        PumpControl();
        
        esp_task_wdt_reset();
    }
}

// task called to startdetermine if pumps in auto mode cycle on | off   
void TasksetupPumpBroadcasting(void *pvParameters) {
  esp_task_wdt_add(NULL);
  TickType_t xLastWake = xTaskGetTickCount();
  for (;;) {
    esp_task_wdt_reset();
    vTaskDelayUntil(&xLastWake, pdMS_TO_TICKS(1000));
    setupPumpBroadcasting();
    esp_task_wdt_reset();
  }
}

void TaskStartServer(void *pvParameters) {
ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
startServer();
xTaskNotifyGive(thSetupFirstPage);
vTaskSuspend(NULL);
}

void TaskSetupFirstPage(void *pvParameters) {
ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
setupFirstPageRoutes();
xTaskNotifyGive(thSetupSecondPage);
vTaskSuspend(NULL);
}

void TaskSetupSecondPage(void *pvParameters) {
ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
setupSecondPageRoutes();
xTaskNotifyGive(thSetupLogDataRoute);
vTaskSuspend(NULL);
}

// Task for dateTimeTicker functionality
void TaskrefreshCurrentTime(void *pv) {
  esp_task_wdt_add(NULL);
  for (;;) {
    refreshCurrentTime();
    esp_task_wdt_reset();
    vTaskDelay(pdMS_TO_TICKS(1000));
  }
}

void TaskSetupLogDataRoute(void *pvParameters) {
ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
setupLogDataRoute();
xTaskNotifyGive(threfreshCurrentTime);
vTaskSuspend(NULL);
}

// task to check if it's time to execute logging functions
void TaskcheckTimeAndAct(void *pvParameters) {
  esp_task_wdt_init;
TickType_t xLastWakeTime = xTaskGetTickCount();
for (;;) {
vTaskDelayUntil(&xLastWakeTime, pdMS_TO_TICKS(1000));
checkTimeAndAct(); 
}}

// task called check if it's time to sync NTP time
void TaskcheckAndSyncTime(void *pvParameters) {
  esp_task_wdt_init;
TickType_t xLastWakeTime = xTaskGetTickCount(); 
for (;;) {
vTaskDelayUntil(&xLastWakeTime, pdMS_TO_TICKS(1000));
checkAndSyncTime();
}}

void TaskSerialPrint(void *pvParameters) {
  esp_task_wdt_init;
for (;;) {
SerialPrint(); // Call function to print commands to Serial Monitor
vTaskDelay(pdMS_TO_TICKS(5000)); // Delay for 10 seconds
}}


void TaskbroadcastTemperatures(void *pvParameters) {
  for (;;) {
    // 1) Sleep 3 s (no WDT watching)
    vTaskDelay(pdMS_TO_TICKS(3000));

    // 2) Register with the WDT for the duration of the broadcast
    esp_task_wdt_add(NULL);
    esp_task_wdt_reset();

    // 3) Send out temperatures over WebSocket
    broadcastTemperatures();

    // 4) Feed again after the I/O
    esp_task_wdt_reset();

    // 5) Unregister
    esp_task_wdt_delete(NULL);
  }
}


// Displays High Water Memory usage in Serial Monitor
void TaskmonitorStacks(void *pvParameters) {
  esp_task_wdt_init;
for (;;) {
//monitorStacks(); // Monitors memory usage of All RTOS Tasks
vTaskDelay(pdMS_TO_TICKS(5000)); // Delay for 60 seconds
}}

void TasklogZeroLengthMessages(void *pvParameters) {
  esp_task_wdt_init;
for (;;) {
logZeroLengthMessages(); // looks for flags set by 0Byte Websocket messages
vTaskDelay(pdMS_TO_TICKS(10000)); // Delay for 60 seconds
}}

// New logger task — pulls events off the queue and appends to pumpX_Log.txt
void TaskLogger(void* pv) {
  LogEvent ev;
  File f;
  for (;;) {
    if (xQueueReceive(logQueue, &ev, portMAX_DELAY)) {
      String fn = "/pump" + String(ev.pumpIndex + 1) + "_Log.txt";
      f = LittleFS.open(fn, FILE_APPEND);
      if (f) {
        f.printf("%s %04d-%02d-%02d %02d:%02d:%02d\n",
                 ev.isStart ? "START" : "STOP",
                 ev.ts.year(),   ev.ts.month(), ev.ts.day(),
                 ev.ts.hour(),   ev.ts.minute(),ev.ts.second());
        f.close();
      }
    }
  }
}


// This task sits entirely idle until you xTaskNotifyGive() it.
// It only registers with the TWDT while doing the work.
void TaskUpdatePumpRuntimes(void *pvParameters) {
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    esp_task_wdt_add(NULL);
    esp_task_wdt_reset();
    if (needToUpdatePumpRuntimes) {
      needToUpdatePumpRuntimes = false;
      updateAllRuntimes();
    }
    esp_task_wdt_reset();
    esp_task_wdt_delete(NULL);
  }
}

// Prints CPU core usage every 5 seconds to Serial Monitor 
void TaskPrintCpuStats(void*) {
  static char buf[1024];
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(5000));
    memset(buf, 0, sizeof(buf));
    vTaskGetRunTimeStats(buf);
    Serial.println(F("------ CPU RUN-TIME STATS ------"));
    Serial.println(buf);
  }
}




void startAllTasks() {

// create the log‐event queue (size = however many concurrent events you expect)
  logQueue = xQueueCreate( 20, sizeof(LogEvent));

  // create the logger (give it a decent stack for LittleFS I/O)
  xTaskCreatePinnedToCore(TaskLogger, "TaskLogger", 4096, nullptr, tskIDLE_PRIORITY + 1, nullptr, 1);

xTaskCreate(TaskSetupRTC, "SetupRTC", 2048, NULL, 1, &thSetupRTC);

xTaskCreate(TaskSetupNetwork, "SetupNetwork", 8192, NULL, 1, &thSetupNetwork);

xTaskCreate(TaskInitNTP, "InitNTP", 4096, NULL, 1, &thInitNTP);

xTaskCreate(TaskInitFileSystem, "InitFileSystem", 4096, NULL, 1, &thInitFileSystem);

xTaskCreate(TaskInitPumps, "InitPumps", 2048, NULL, 1, &thInitPumps);

//xTaskCreatePinnedToCore(TaskUpdateTemperatures, "UpdateTemperatures", 4096, NULL, 1, &thUpdateTemperatures, 1);
xTaskCreate(TaskUpdateTemperatures, "UpdateTemperature", 4096, NULL, 5, &thUpdateTemperatures);

//xTaskCreatePinnedToCore(TaskPumpControl, "PumpControl", 4096, NULL, 2, &thPumpControl, 0);
xTaskCreate(TaskPumpControl, "PumpControl", 4096, NULL, 5, &thPumpControl);

//xTaskCreatePinnedToCore( TasksetupPumpBroadcasting, "setupPumpBroadcasting", 4096, NULL, 2, &thsetupPumpBroadcasting, 0);
xTaskCreate(TasksetupPumpBroadcasting, "setupPumpBroadcasting", 4096, NULL, 2, &thsetupPumpBroadcasting);

xTaskCreate(TaskStartServer, "StartServer", 4096, NULL, 1, &thStartServer);

xTaskCreate(TaskSetupFirstPage, "SetupFirstPage", 2048, NULL, 1, &thSetupFirstPage);

xTaskCreate(TaskSetupSecondPage, "SetupSecondPage", 4096, NULL, 1, &thSetupSecondPage);

//xTaskCreatePinnedToCore( TaskrefreshCurrentTime, "refreshCurrentTime", 8192, NULL, 2, &threfreshCurrentTime, 1);
xTaskCreate(TaskrefreshCurrentTime, "refreshCurrentTime", 8192, NULL, 2, &threfreshCurrentTime);

xTaskCreate(TaskSetupLogDataRoute, "SetupLogDataRoute", 2048, NULL, 1, &thSetupLogDataRoute);

xTaskCreate(TaskcheckTimeAndAct, "checkTimeAndAct", 4096, NULL, 2, &thcheckTimeAndAct);

xTaskCreate(TaskcheckAndSyncTime, "checkAndSyncTime", 4096, NULL, 2, &thcheckAndSyncTime);

xTaskCreate(TaskSerialPrint, "SerialPrint", 2048, NULL, 1, &thSerialPrint);

//xTaskCreatePinnedToCore( TaskbroadcastTemperatures, "broadcastTemperatures", 4096, NULL, 2, &thbroadcastTemperatures, 0);
xTaskCreate(TaskbroadcastTemperatures, "broadcastTemperatures", 4096, NULL, 4, &thbroadcastTemperatures);

xTaskCreate(TaskmonitorStacks, "monitorStacks", 2048, NULL, 1, &thmonitorStacks);

xTaskCreate(TasklogZeroLengthMessages, "logZeroLengthMessages", 2048, NULL, 1, &thlogZeroLengthMessages);

xTaskCreate(TaskUpdatePumpRuntimes, "UpdatePumpRuntimes", 8192, NULL, 1, &thUpdatePumpRuntimes);

//xTaskCreatePinnedToCore(TaskPrintCpuStats, "CPUSTATS", 2048, nullptr, tskIDLE_PRIORITY+1, &thPrintCpuStats, 1);
xTaskCreate(TaskPrintCpuStats, "CPUSTATS", 2048, nullptr, tskIDLE_PRIORITY+1, &thPrintCpuStats);

} 

#include "WebServerManager.h" 
#include "Logging.h"
#include "Config.h"
#include "PumpManager.h"
#include <FS.h>
#include <LittleFS.h>
#include "RTCManager.h" // For getCurrentDateString()
#include <ESPAsyncWebServer.h>
#include "SecondWebpage.h"
#include <ArduinoJson.h> // Make sure to include ArduinoJson library
#include <RTClib.h>
#include "uptime_formatter.h"
#include "TemperatureControl.h" // For temperature variables
#include "esp_task_wdt.h" // Include this to use esp_task_wdt_reset()
#include "FileSystemManager.h"


// Global flag to indicate that pump runtime data needs to be updated
volatile bool needToUpdatePumpRuntimes = false;
extern TaskHandle_t thUpdatePumpRuntimes;

// Extern declarations for global variables
extern int pumpStates[10];
extern int pumpModes[10];

extern float panelT;           
extern float CSupplyT;         
extern float storageT;         
extern float outsideT;         
extern float CircReturnT;      
extern float supplyT;          
extern float CreturnT;         
extern float DhwSupplyT;       
extern float DhwReturnT;       
extern float HeatingSupplyT;   
extern float HeatingReturnT;   
extern float dhwT;             
extern float PotHeatXinletT;   
extern float PotHeatXoutletT;  

extern DateTime CurrentTime; // Assuming this is declared elsewhere

// Initialize the server and WebSocket
AsyncWebServer server(80);
AsyncWebSocket ws("/ws"); // Create a WebSocket endpoint at "/ws"

// Function prototypes
void startServer();
void initWebSocket();
void handleWebSocketEvent(AsyncWebSocket* server, AsyncWebSocketClient* client, AwsEventType type,
                          void* arg, uint8_t* data, size_t len);
void handleWebSocketMessage(void* arg, uint8_t* data, size_t len);
void handleSetPumpMode(String message);
void handleRequestLogData(String message);
void sendPumpStatuses(AsyncWebSocketClient* client);
void sendTemperatures(AsyncWebSocketClient* client);
String getFormattedTime();
String getFormattedDate();
void sendDateTime(AsyncWebSocketClient* client);
void sendUptime(AsyncWebSocketClient* client);
void sendAllData(AsyncWebSocketClient* client);
void broadcastMessageOverWebSocket(const String& message, const String& messageType);
DateTime parseDateTimeFromLogFile(const String& datetimeStr);
unsigned long calculateTotalLogRuntime(const String& logFilename);
String prepareLogData(int pumpIndex, String timeframe);
String formatRuntime(long totalSeconds);
unsigned long aggregateDailyLogsReport(int pumpIndex, DateTime currentTime);
unsigned long aggregatePreviousDailyLogsReport(int pumpIndex, DateTime currentTime);
unsigned long aggregateMonthlyLogsReport(int pumpIndex, DateTime currentTime);
unsigned long aggregatePreviousMonthlyLogsReport(int pumpIndex, DateTime currentTime);
unsigned long aggregateYearlyLogsReport(int pumpIndex, DateTime currentTime);
unsigned long aggregatePreviousYearlyLogsReport(int pumpIndex, DateTime currentTime);
unsigned long aggregateDecadeLogsReport(int pumpIndex, DateTime currentTime);
void setupRoutes();
void setupLogDataRoute();
void updateAllRuntimes();

void sendConfigurationValues(AsyncWebSocketClient* client) {
    if (client && client->queueIsFull()) {
        Serial.println("[Warning] Client queue is full, skipping configuration data transmission.");
        return;
    }

    String configData = "Configuration:";

    // Helper function to validate and format configuration values
    auto validateConfigValue = [](float value) -> String {
        if (isnan(value)) {
            return "N/A";
        }
        return String(value, 2);
    };

    configData += "panelTminimum:" + validateConfigValue(panelTminimum);
    configData += ",PanelOnDifferential:" + validateConfigValue(PanelOnDifferential);
    configData += ",PanelLowDifferential:" + validateConfigValue(PanelLowDifferential);
    configData += ",PanelOffDifferential:" + validateConfigValue(PanelOffDifferential);
    configData += ",Boiler_Circ_On:" + validateConfigValue(Boiler_Circ_On);
    configData += ",Boiler_Circ_Off:" + validateConfigValue(Boiler_Circ_Off);
    configData += ",StorageHeatingLimit:" + validateConfigValue(StorageHeatingLimit);
    configData += ",Circ_Pump_On:" + validateConfigValue(Circ_Pump_On);
    configData += ",Circ_Pump_Off:" + validateConfigValue(Circ_Pump_Off);
    configData += ",Heat_Tape_On:" + validateConfigValue(Heat_Tape_On);
    configData += ",Heat_Tape_Off:" + validateConfigValue(Heat_Tape_Off);

    client->text(configData);
}

void serveFavicon(AsyncWebServer& server) {
    // We have access to LittleFS here
    server.serveStatic("/favicon.png", LittleFS, "/favicon.png");
}

// Start the server
void startServer() {
    serveFavicon(server);     // sets up the route
    initWebSocket(); // Initialize WebSocket
    setupRoutes();   // Setup additional routes for listing and downloading files
    server.begin();  // Start the server
}

// Initialize the WebSocket
void initWebSocket() {
    ws.onEvent(handleWebSocketEvent);
    server.addHandler(&ws);
}

void setAllPumpsMode(int mode) {
    // Set all pumps to the specified mode
    for (int i = 0; i < 10; i++) {
        pumpModes[i] = mode;
    }

    // Log the action
    if (mode == PUMP_AUTO) {
        Serial.println("All pumps set to AUTO via web button.");
    } else if (mode == PUMP_OFF) {
        Serial.println("All pumps turned OFF via web button.");
    }

    // Notify clients of the updated pump statuses
    sendPumpStatuses(nullptr);
}

// Handle WebSocket events
void handleWebSocketEvent(AsyncWebSocket* server,
                          AsyncWebSocketClient* client,
                          AwsEventType type,
                          void* arg,
                          uint8_t* data,
                          size_t len) {
    if (type == WS_EVT_CONNECT) {
        Serial.println("WebSocket client connected");

        // Immediately send heating-call status
        int dhwCall   = digitalRead(DHW_HEATING_PIN)   == LOW;
        int heatCall = digitalRead(FURNACE_HEATING_PIN) == LOW;
        sendHeatingCallStatus(dhwCall, heatCall);

        // Send full snapshot of all data
        if (!client->queueIsFull()) {
            sendAllData(client);
            sendConfigurationValues(client);
        }
    }
    else if (type == WS_EVT_DISCONNECT) {
        Serial.println("WebSocket client disconnected");
    }
    else if (type == WS_EVT_DATA) {
        AwsFrameInfo* info = (AwsFrameInfo*)arg;
        // Only handle text frames
        if (info->opcode == WS_TEXT) {
            // null-terminate incoming payload
            data[len] = '\0';
            String msg = String((char*)data);

            // Special case: uptime requests every second
            if (msg == "getUptime") {
                sendUptime(client);
                return; // done
            }

            // All other messages go to your existing parser
            handleWebSocketMessage(arg, data, len);
        }
    }
}


// Handle incoming WebSocket messages
void handleWebSocketMessage(void* arg, uint8_t* data, size_t len) {
    AwsFrameInfo* info = (AwsFrameInfo*)arg;
    if (info->opcode == WS_TEXT) {
        data[len] = '\0'; // Ensure null-termination
        String message = String((char*)data);
        Serial.print("Received WS message: ");
        Serial.println(message);
        
        if (message.startsWith("setPumpMode:")) {
            handleSetPumpMode(message);
        } else if (message.startsWith("requestLogData")) {
            handleRequestLogData(message);
        } else if (message.equals("updateAllRuntimes")) {
            // Set the flag and notify the task
            needToUpdatePumpRuntimes = true;
            xTaskNotifyGive(thUpdatePumpRuntimes);
        }
        
        else if (message.startsWith("setPumpMode:")) {
            handleSetPumpMode(message);
        } else if (message.equals("setAllPumps:auto")) {
            setAllPumpsMode(PUMP_AUTO);
        } else if (message.equals("setAllPumps:off")) {
            setAllPumpsMode(PUMP_OFF);
        } else if (message.equals("updateAllRuntimes")) {
            
        }
        
    }
}

// Handle setting pump mode
void handleSetPumpMode(String message) {
    int firstColon = message.indexOf(':');
    int secondColon = message.indexOf(':', firstColon + 1);
    if (firstColon != -1 && secondColon != -1) {
        int pumpIndex = message.substring(firstColon + 1, secondColon).toInt() - 1; // Adjust for 0-based index
        String mode = message.substring(secondColon + 1);
        mode.toLowerCase(); // Ensure mode is in lowercase

        if (pumpIndex >= 0 && pumpIndex < 10) {
            // Only update if there is a change
            int newMode = PUMP_AUTO; // Default to "auto"
            if (mode == "on") {
                newMode = PUMP_ON;
            } else if (mode == "off") {
                newMode = PUMP_OFF;
            }

            if (pumpModes[pumpIndex] != newMode) {
                pumpModes[pumpIndex] = newMode;
                Serial.printf("Pump %d mode set to %s\n", pumpIndex + 1, mode.c_str());
                sendPumpStatuses(nullptr); // Broadcast only if the state changes
            }
        } else {
            Serial.println("Invalid pump index received.");
        }
    }
}


// Handle log data requests
void handleRequestLogData(String message) {
    // Expected format: requestLogData:pumpIndex:timeframe
    int firstColon = message.indexOf(':');
    int secondColon = message.lastIndexOf(':');
    if (firstColon != -1 && secondColon != -1 && secondColon > firstColon) {
        int pumpIndex = message.substring(firstColon + 1, secondColon).toInt() - 1; // Adjusting for 0-based index
        String timeframe = message.substring(secondColon + 1);

        // Prepare and send the log data
        String logData = prepareLogData(pumpIndex, timeframe);
        ws.textAll(logData);
    } else {
        Serial.println("Invalid requestLogData message format.");
    }
}

// Send pump statuses to client
void sendPumpStatuses(AsyncWebSocketClient* client) {
    DynamicJsonDocument doc(2048);
    JsonArray pumps = doc.to<JsonArray>();

    for (int i = 0; i < NUM_PUMPS; i++) {
        JsonObject pump = pumps.createNestedObject();
        pump["pumpIndex"] = i + 1; // Adjust for 1-based indexing if needed
        pump["name"] = pumpNames[i]; // Include pump name
        pump["state"] = pumpStates[i] == PUMP_ON ? "ON" : "OFF";

        String modeStr;
        switch (pumpModes[i]) {
            case PUMP_ON:
                modeStr = "on";
                break;
            case PUMP_OFF:
                modeStr = "off";
                break;
            case PUMP_AUTO:
                modeStr = "auto";
                break;
            default:
                modeStr = "unknown";
                break;
        }
        pump["mode"] = modeStr;
    }

    String pumpStatusData;
    serializeJson(pumps, pumpStatusData);

    if (client) {
        client->text("PumpStatus:" + pumpStatusData);
    } else {
        ws.textAll("PumpStatus:" + pumpStatusData);
    }
}

// **New: Send Updated Temperatures**
void sendUpdatedTemperatures() {
    // This function can be called when changes are detected
    broadcastTemperatures();
}

// Send temperature data to client
void sendTemperatures(AsyncWebSocketClient* client) {
    String tempData = "Temperatures:";

    // Existing temperatures
    tempData += "panelT:" + String(panelT) + ",";
    tempData += "CSupplyT:" + String(CSupplyT) + ",";
    tempData += "storageT:" + String(storageT) + ",";
    tempData += "outsideT:" + String(outsideT) + ",";
    tempData += "CircReturnT:" + String(CircReturnT) + ",";
    tempData += "supplyT:" + String(supplyT) + ",";
    tempData += "CreturnT:" + String(CreturnT) + ",";
    tempData += "DhwSupplyT:" + String(DhwSupplyT) + ",";
    tempData += "DhwReturnT:" + String(DhwReturnT) + ",";
    tempData += "HeatingSupplyT:" + String(HeatingSupplyT) + ",";
    tempData += "HeatingReturnT:" + String(HeatingReturnT) + ",";
    tempData += "dhwT:" + String(dhwT) + ",";
    tempData += "PotHeatXinletT:" + String(PotHeatXinletT) + ",";
    tempData += "PotHeatXoutletT:" + String(PotHeatXoutletT) + ",";

    // **New temperature variables**
    tempData += "pt1000Current:" + String(pt1000Current) + ",";
    tempData += "pt1000Average:" + String(pt1000Average) + ",";

    // DTemp1 to DTemp13 and their averages
    for (int i = 0; i < NUM_SENSORS; i++) {
        tempData += "DTemp" + String(i + 1) + ":" + String(DTemp[i]) + ",";
        tempData += "DTempAverage" + String(i + 1) + ":" + String(DTempAverage[i]) + ",";
    }

    // Remove the trailing comma
    if (tempData.endsWith(",")) {
        tempData.remove(tempData.length() - 1);
    }

    client->text(tempData);
}


// Get formatted time
String getFormattedTime() {
    DateTime now = getCurrentTimeAtomic();
    char buffer[9]; // HH:MM:SS
    snprintf(buffer, sizeof(buffer), "%02d:%02d:%02d", now.hour(), now.minute(), now.second());
    return String(buffer);
}

// Get formatted date
String getFormattedDate() {
    DateTime now = getCurrentTimeAtomic();
    char buffer[11]; // YYYY-MM-DD
    snprintf(buffer, sizeof(buffer), "%04d-%02d-%02d", now.year(), now.month(), now.day());
    return String(buffer);
}

// Send date and time to client
void sendDateTime(AsyncWebSocketClient* client) {
    String dateTimeData = "DateTime:currentTime:" + getFormattedTime() + ",currentDate:" + getFormattedDate();
    client->text(dateTimeData);
}

// Send uptime to client
void sendUptime(AsyncWebSocketClient* client) {
    String uptimeData = "Uptime:" + uptime_formatter::getUptime();
    client->text(uptimeData);
}

void sendAllData(AsyncWebSocketClient* client) {
    if (client && client->queueIsFull()) {
        Serial.println("[Warning] Client queue is full, skipping data transmission.");
        return;
    }

    sendPumpStatuses(client);

    // Add mutex and validation to temperature broadcasting
    if (xSemaphoreTake(temperatureMutex, portMAX_DELAY)) {
        String tempData = "Temperatures:";

        // Helper lambda to validate temperature
        auto validateTemp = [](float temp) -> String {
            if (isnan(temp)) {
                return "N/A";
            }
            return String(temp, 2);
        };

        // Build the temperature message
        tempData += "panelT:" + validateTemp(panelT);
        tempData += ",CSupplyT:" + validateTemp(CSupplyT);
        tempData += ",storageT:" + validateTemp(storageT);
        tempData += ",outsideT:" + validateTemp(outsideT);
        tempData += ",CircReturnT:" + validateTemp(CircReturnT);
        tempData += ",supplyT:" + validateTemp(supplyT);
        tempData += ",CreturnT:" + validateTemp(CreturnT);
        tempData += ",DhwSupplyT:" + validateTemp(DhwSupplyT);
        tempData += ",DhwReturnT:" + validateTemp(DhwReturnT);
        tempData += ",HeatingSupplyT:" + validateTemp(HeatingSupplyT);
        tempData += ",HeatingReturnT:" + validateTemp(HeatingReturnT);
        tempData += ",dhwT:" + validateTemp(dhwT);
        tempData += ",PotHeatXinletT:" + validateTemp(PotHeatXinletT);
        tempData += ",PotHeatXoutletT:" + validateTemp(PotHeatXoutletT);

        // **Include new temperatures**
        tempData += ",pt1000Current:" + validateTemp(pt1000Current);
        tempData += ",pt1000Average:" + validateTemp(pt1000Average);

        // Include DTemp1 to DTemp13 and their averages
        for (int i = 0; i < NUM_SENSORS; i++) {
            tempData += ",DTemp" + String(i + 1) + ":" + validateTemp(DTemp[i]);
            tempData += ",DTempAverage" + String(i + 1) + ":" + validateTemp(DTempAverage[i]);
        }

        // Remove any unintended leading spaces or commas
        tempData.replace("Temperatures:,", "Temperatures:");

        // Check if any temperature is valid
        if (tempData.length() > strlen("Temperatures:")) {
            client->text(tempData);
        } else {
            Serial.println("[Warning] No valid temperature data to broadcast.");
        }

        // Release the mutex after operation
        xSemaphoreGive(temperatureMutex);
    } else {
        Serial.println("Failed to take temperatureMutex in sendAllData.");
    }

    sendDateTime(client);
    sendUptime(client);
}




// Broadcast a message over WebSocket
void broadcastMessageOverWebSocket(const String& message, const String& messageType) {
    if (message.length() > 0) {
        ws.textAll(message);
    } else {
        Serial.println("[Error] Attempted to send zero-length WebSocket message: " + messageType);
    }
}

// Parse date and time from log file
DateTime parseDateTimeFromLogFile(const String& datetimeStr) {
    // Parses datetime string in "YYYY-MM-DD HH:MM:SS" format and returns a DateTime object
    int year = datetimeStr.substring(0, 4).toInt();
    int month = datetimeStr.substring(5, 7).toInt();
    int day = datetimeStr.substring(8, 10).toInt();
    int hour = datetimeStr.substring(11, 13).toInt();
    int minute = datetimeStr.substring(14, 16).toInt();
    int second = datetimeStr.substring(17).toInt(); // Assuming the rest of the string is seconds
    return DateTime(year, month, day, hour, minute, second);
}

// Calculate total log runtime
unsigned long calculateTotalLogRuntime(const String& logFilename) {
    File logFile = openLogFile(logFilename, "r");
    if (!logFile) {
        // Error message already handled in openLogFile
        return 0;
    }
    unsigned long totalRuntime = 0;
    DateTime lastStartTime;
    bool isPumpRunning = false;
    while (logFile.available()) {
        String line = logFile.readStringUntil('\n');
        if (line.startsWith("START")) {
            lastStartTime = parseDateTimeFromLogFile(line.substring(6));
            isPumpRunning = true;
        } else if (line.startsWith("STOP")) {
            DateTime stopTime = parseDateTimeFromLogFile(line.substring(5));
            if (isPumpRunning) {
                totalRuntime += (stopTime.unixtime() - lastStartTime.unixtime());
                isPumpRunning = false;
            }
        }
    }
    if (isPumpRunning) {
        DateTime currentTime = getCurrentTimeAtomic();
        totalRuntime += (currentTime.unixtime() - lastStartTime.unixtime());
    }
    logFile.close();
    return totalRuntime;
}

// Prepare log data for a given pump and timeframe
String prepareLogData(int pumpIndex, String timeframe) {
    unsigned long runtimeSeconds = 0;
    DateTime currentTime = getCurrentTimeAtomic(); // Get the current time

    if (timeframe == "day") {
        runtimeSeconds = aggregateDailyLogsReport(pumpIndex, currentTime);
    } else if (timeframe == "month") {
        runtimeSeconds = aggregateMonthlyLogsReport(pumpIndex, currentTime);
    } else if (timeframe == "year") {
        runtimeSeconds = aggregateYearlyLogsReport(pumpIndex, currentTime);
    } else if (timeframe == "decade") {
        runtimeSeconds = aggregateDecadeLogsReport(pumpIndex, currentTime);
    } else if (timeframe == "prevDay" || timeframe == "yesterday") {
        runtimeSeconds = aggregatePreviousDailyLogsReport(pumpIndex, currentTime);
    } else if (timeframe == "prevMonth" || timeframe == "lastMonth") {
        runtimeSeconds = aggregatePreviousMonthlyLogsReport(pumpIndex, currentTime);
    } else if (timeframe == "prevYear" || timeframe == "lastYear") {
        runtimeSeconds = aggregatePreviousYearlyLogsReport(pumpIndex, currentTime);
    } else {
        // Handle invalid timeframe
        Serial.println("Invalid timeframe requested: " + timeframe);
    }
    return String(runtimeSeconds);
}

// Format runtime from seconds into "2h 15m 30s" format
String formatRuntime(long totalSeconds) {
    long hours = totalSeconds / 3600;
    long minutes = (totalSeconds % 3600) / 60;
    long seconds = totalSeconds % 60;
    // Format the string as "2h 15m 30s"
    String formattedRuntime = "";
    if (hours > 0) formattedRuntime += String(hours) + "h ";
    if (minutes > 0 || hours > 0) formattedRuntime += String(minutes) + "m ";
    formattedRuntime += String(seconds) + "s";
    return formattedRuntime;
}

// Function to aggregate daily logs
unsigned long aggregateDailyLogsReport(int pumpIndex, DateTime currentTime) {
    String logFilename = "/pump" + String(pumpIndex + 1) + "_Log.txt";
    // Calculate the total runtime directly from the log file
    unsigned long totalRuntime = calculateTotalLogRuntime(logFilename);
    return totalRuntime; // Return total runtime in seconds
}

// Function to aggregate previous day's logs
unsigned long aggregatePreviousDailyLogsReport(int pumpIndex, DateTime currentTime) {
    String dailyLogFilename = "/pump" + String(pumpIndex + 1) + "_Daily.txt";
    File dailyLogFile = openLogFile(dailyLogFilename, "r");
    unsigned long prevDayRuntimeSeconds = 0;
    if (!dailyLogFile) {
        // Error message already handled in openLogFile
        return prevDayRuntimeSeconds;
    }
    // Get the previous day's date
    DateTime prevDay = currentTime - TimeSpan(1, 0, 0, 0);
    String prevDayStr = String(prevDay.year()) + "-" +
                        (prevDay.month() < 10 ? "0" : "") + String(prevDay.month()) + "-" +
                        (prevDay.day() < 10 ? "0" : "") + String(prevDay.day());
    while (dailyLogFile.available()) {
        String line = dailyLogFile.readStringUntil('\n');
        line.trim(); // Remove any leading/trailing whitespace
        // Extract date and runtime
        int spaceIndex = line.indexOf(' ');
        if (spaceIndex != -1) {
            String datePart = line.substring(0, spaceIndex);
            if (datePart == prevDayStr) {
                // Find "Total Runtime:" and extract the runtime value
                int runtimeStartIndex = line.indexOf("Total Runtime:") + String("Total Runtime:").length();
                int secondsIndex = line.indexOf("seconds", runtimeStartIndex);
                if (runtimeStartIndex != -1 && secondsIndex != -1) {
                    String runtimeStr = line.substring(runtimeStartIndex, secondsIndex);
                    runtimeStr.trim();
                    unsigned long runtime = runtimeStr.toInt();
                    prevDayRuntimeSeconds += runtime;
                }
            }
        }
    }
    dailyLogFile.close();
    return prevDayRuntimeSeconds;
}

// Function to aggregate monthly logs
unsigned long aggregateMonthlyLogsReport(int pumpIndex, DateTime currentTime) {
    String dailyLogFilename = "/pump" + String(pumpIndex + 1) + "_Daily.txt";
    File dailyLogFile = openLogFile(dailyLogFilename, "r");
    if (!dailyLogFile) {
        // Error message already handled in openLogFile
        return 0; // Return 0 seconds if the file is not found
    }
    unsigned long totalRuntimeSeconds = 0;
    // Create a buffer to hold the current month as a string (e.g., "2024-09")
    char currentMonth[8];
    snprintf(currentMonth, sizeof(currentMonth), "%04d-%02d", currentTime.year(), currentTime.month());
    
    // Process each line in the daily log file
    while (dailyLogFile.available()) {
        String line = dailyLogFile.readStringUntil('\n');
        line.trim(); // Remove leading/trailing whitespace
        // Find the date and runtime in the line
        int dateSeparatorIndex = line.indexOf(' ');
        if (dateSeparatorIndex != -1) {
            String date = line.substring(0, dateSeparatorIndex);
            // Check if the log entry belongs to the current month
            if (date.startsWith(currentMonth)) {
                // Extract the runtime for this entry
                int runtimeStartIndex = line.indexOf("Total Runtime: ") + 15;
                int secondsIndex = line.indexOf(" seconds", runtimeStartIndex);
                if (runtimeStartIndex != -1 && secondsIndex != -1) {
                    unsigned long runtime = line.substring(runtimeStartIndex, secondsIndex).toInt();
                    totalRuntimeSeconds += runtime;
                }
            }
        }
    }
    dailyLogFile.close();
    // Add today's runtime
    unsigned long todayRuntime = aggregateDailyLogsReport(pumpIndex, currentTime);
    totalRuntimeSeconds += todayRuntime;
    return totalRuntimeSeconds;
}

// Function to aggregate previous month's logs
unsigned long aggregatePreviousMonthlyLogsReport(int pumpIndex, DateTime currentTime) {
    String monthlyLogFilename = "/pump" + String(pumpIndex + 1) + "_Monthly.txt";
    File monthlyLogFile = openLogFile(monthlyLogFilename, "r");
    unsigned long prevMonthRuntimeSeconds = 0;
    if (!monthlyLogFile) {
        // Error message already handled in openLogFile
        return prevMonthRuntimeSeconds;
    }
    // Get the previous month string (e.g., "2023-08")
    int prevMonth = currentTime.month() - 1;
    int prevYear = currentTime.year();
    if (prevMonth == 0) {
        prevMonth = 12;
        prevYear -= 1;
    }
    char prevMonthStr[8];
    snprintf(prevMonthStr, sizeof(prevMonthStr), "%04d-%02d", prevYear, prevMonth);
    // Read all lines and aggregate runtime values for the previous month
    while (monthlyLogFile.available()) {
        String line = monthlyLogFile.readStringUntil('\n');
        if (line.startsWith(prevMonthStr)) {
            int indexStart = line.indexOf("Total Runtime: ") + 15;
            int indexEnd = line.indexOf(" seconds", indexStart);
            if (indexStart != -1 && indexEnd != -1) {
                prevMonthRuntimeSeconds += line.substring(indexStart, indexEnd).toInt();
            }
        }
    }
    monthlyLogFile.close();
    return prevMonthRuntimeSeconds;
}

// Function to aggregate yearly logs
unsigned long aggregateYearlyLogsReport(int pumpIndex, DateTime currentTime) {
    unsigned long monthRuntimeSeconds = aggregateMonthlyLogsReport(pumpIndex, currentTime);
    String monthlyLogFilename = "/pump" + String(pumpIndex + 1) + "_Monthly.txt";
    File monthlyLogFile = openLogFile(monthlyLogFilename, "r");
    unsigned long totalRuntimeSeconds = monthRuntimeSeconds; // Start with the current month's runtime
    if (!monthlyLogFile) {
        // Error message already handled in openLogFile
        return totalRuntimeSeconds;
    }
    // Current year as a string (e.g., "2024")
    char currentYear[5];
    snprintf(currentYear, sizeof(currentYear), "%04d", currentTime.year());
    // Read all lines and aggregate runtime values for the current year
    while (monthlyLogFile.available()) {
        String line = monthlyLogFile.readStringUntil('\n');
        if (line.startsWith(currentYear)) { // Check if the log entry belongs to the current year
            int indexStart = line.indexOf("Total Runtime: ") + 15;
            int indexEnd = line.indexOf(" seconds", indexStart);
            if (indexStart != -1 && indexEnd != -1) {
                // Accumulate elapsed runtime for all months except the current month
                totalRuntimeSeconds += line.substring(indexStart, indexEnd).toInt();
            }
        }
    }
    monthlyLogFile.close();
    return totalRuntimeSeconds;
}

// Function to aggregate previous year's logs
unsigned long aggregatePreviousYearlyLogsReport(int pumpIndex, DateTime currentTime) {
    String yearlyLogFilename = "/pump" + String(pumpIndex + 1) + "_Yearly.txt";
    File yearlyLogFile = openLogFile(yearlyLogFilename, "r");
    unsigned long prevYearRuntimeSeconds = 0;
    if (!yearlyLogFile) {
        // Error message already handled in openLogFile
        return prevYearRuntimeSeconds;
    }
    // Get the previous year string (e.g., "2023")
    int prevYear = currentTime.year() - 1;
    char prevYearStr[5];
    snprintf(prevYearStr, sizeof(prevYearStr), "%04d", prevYear);
    // Read all lines and aggregate runtime values for the previous year
    while (yearlyLogFile.available()) {
        String line = yearlyLogFile.readStringUntil('\n');
        if (line.startsWith(prevYearStr)) {
            int indexStart = line.indexOf("Total Runtime: ") + 15;
            int indexEnd = line.indexOf(" seconds", indexStart);
            if (indexStart != -1 && indexEnd != -1) {
                prevYearRuntimeSeconds += line.substring(indexStart, indexEnd).toInt();
            }
        }
    }
    yearlyLogFile.close();
    return prevYearRuntimeSeconds;
}

// Function to aggregate decade logs
unsigned long aggregateDecadeLogsReport(int pumpIndex, DateTime currentTime) {
    String yearlyLogFilename = "/pump" + String(pumpIndex + 1) + "_Yearly.txt";
    File yearlyLogFile = openLogFile(yearlyLogFilename, "r");
    unsigned long totalRuntimeSeconds = aggregateYearlyLogsReport(pumpIndex, currentTime); // Start with current year's runtime
    if (!yearlyLogFile) {
        // Error message already handled in openLogFile
        return totalRuntimeSeconds;
    }
    int currentYear = currentTime.year();
    while (yearlyLogFile.available()) {
        String line = yearlyLogFile.readStringUntil('\n');
        int logYear = line.substring(0, line.indexOf(' ')).toInt();
        if (logYear < currentYear) {
            int runtimeStartIndex = line.indexOf("Total Runtime: ") + 15;
            int secondsIndex = line.indexOf(" seconds", runtimeStartIndex);
            if (runtimeStartIndex != -1 && secondsIndex != -1) {
                totalRuntimeSeconds += line.substring(runtimeStartIndex, secondsIndex).toInt();
            }
        }
    }
    yearlyLogFile.close();
    return totalRuntimeSeconds;
}

// Setup routes for the server
void setupRoutes() {
    // Existing route handlers
    server.on("/list-logs", HTTP_GET, [](AsyncWebServerRequest* request) {
        File root = LittleFS.open("/");
        if (!root || !root.isDirectory()) {
            request->send(500, "text/plain", "Failed to open directory");
            return;
        }
        String json = "[";
        File file = root.openNextFile();
        bool first = true;
        while (file) {
            if (!first) json += ",";
            json += "\"" + String(file.name()) + "\"";
            first = false;
            file = root.openNextFile();
        }
        json += "]";
        request->send(200, "application/json", json);
    });

    // Serve a specific log file for download from the root directory
    server.on("/download-log", HTTP_GET, [](AsyncWebServerRequest* request) {
        if (request->hasParam("file")) {
            String filename = request->getParam("file")->value();
            // Security check: avoid directory traversal
            if (filename.indexOf('/') != -1 || filename.indexOf('\\') != -1) {
                request->send(400, "text/plain", "Invalid file path");
                return;
            }
            // Debug: Check if file exists
            String filePath = "/" + filename; // Assuming files are in the root directory
            if (LittleFS.exists(filePath)) {
                Serial.println("Sending file: " + filePath);
                request->send(LittleFS, filePath, String(), true);
            } else {
                Serial.println("File not found: " + filePath);
                request->send(404, "text/plain", "File not found");
            }
        } else {
            request->send(400, "text/plain", "Missing file parameter");
        }
    });

    // Setup log data route
    setupLogDataRoute();
}

// Setup log data route
void setupLogDataRoute() {
    server.on("/get-log-data", HTTP_GET, [](AsyncWebServerRequest* request) {
        if (request->hasParam("pumpIndex") && request->hasParam("timeframe")) {
            String pumpIndexParam = request->getParam("pumpIndex")->value();
            String timeframe = request->getParam("timeframe")->value();
            int pumpIndex = pumpIndexParam.toInt() - 1; // Adjusting for 0-based index
            unsigned long runtime = 0;
            DateTime currentTime = getCurrentTimeAtomic(); // Get the current time
            if (timeframe == "day") {
                runtime = aggregateDailyLogsReport(pumpIndex, currentTime);
            } else if (timeframe == "prevDay" || timeframe == "yesterday") {
                runtime = aggregatePreviousDailyLogsReport(pumpIndex, currentTime);
            } else if (timeframe == "month") {
                runtime = aggregateMonthlyLogsReport(pumpIndex, currentTime);
            } else if (timeframe == "prevMonth" || timeframe == "lastMonth") {
                runtime = aggregatePreviousMonthlyLogsReport(pumpIndex, currentTime);
            } else if (timeframe == "year") {
                runtime = aggregateYearlyLogsReport(pumpIndex, currentTime);
            } else if (timeframe == "prevYear" || timeframe == "lastYear") {
                runtime = aggregatePreviousYearlyLogsReport(pumpIndex, currentTime);
            } else if (timeframe == "total" || timeframe == "decade") {
                runtime = aggregateDecadeLogsReport(pumpIndex, currentTime);
            } else {
                request->send(400, "application/json", "{\"error\":\"Invalid timeframe\"}");
                return;
            }
            // Prepare the JSON response
            DynamicJsonDocument doc(1024);
            doc["runtime"] = runtime;
            String response;
            serializeJson(doc, response);
            request->send(200, "application/json", response);
        } else {
            request->send(400, "application/json", "{\"error\":\"Missing parameters\"}");
        }
    });
}

// Respond to 'Update All' request from Webpage
// In WebServerManager.cpp

void updateAllRuntimes() 
{
    DateTime currentTime = getCurrentTimeAtomic(); 
    DynamicJsonDocument doc(4096);
    JsonArray data = doc.createNestedArray("data");

    // We have 10 pumps, 0-based
    for (int i = 0; i < 10; i++) {
        
        // CHUNK #1: daily
        unsigned long dayRuntimeSeconds = aggregateDailyLogsReport(i, currentTime);
        vTaskDelay(1);             
        esp_task_wdt_reset();      // Let other tasks run, reset WDT

        // CHUNK #2: prevDaily
        unsigned long prevDayRuntimeSeconds = aggregatePreviousDailyLogsReport(i, currentTime);
        vTaskDelay(1);             
        esp_task_wdt_reset();

        // CHUNK #3: monthly
        unsigned long monthRuntimeSeconds = aggregateMonthlyLogsReport(i, currentTime);
        vTaskDelay(1);
        esp_task_wdt_reset();

        // CHUNK #4: prevMonthly
        unsigned long prevMonthRuntimeSeconds = aggregatePreviousMonthlyLogsReport(i, currentTime);
        vTaskDelay(1);
        esp_task_wdt_reset();

        // CHUNK #5: yearly
        unsigned long yearRuntimeSeconds = aggregateYearlyLogsReport(i, currentTime);
        vTaskDelay(1);
        esp_task_wdt_reset();

        // CHUNK #6: prevYear
        unsigned long prevYearRuntimeSeconds = aggregatePreviousYearlyLogsReport(i, currentTime);
        vTaskDelay(1);
        esp_task_wdt_reset();

        // CHUNK #7: total (decade)
        unsigned long totalRuntimeSeconds = aggregateDecadeLogsReport(i, currentTime);
        vTaskDelay(1);
        esp_task_wdt_reset();

        // Now build JSON for this pump
        JsonObject pumpData = data.createNestedObject();
        pumpData["pumpIndex"] = i + 1;  // 1-based index for the webpage
        pumpData["day"]       = dayRuntimeSeconds;
        pumpData["prevDay"]   = prevDayRuntimeSeconds;
        pumpData["month"]     = monthRuntimeSeconds;
        pumpData["prevMonth"] = prevMonthRuntimeSeconds;
        pumpData["year"]      = yearRuntimeSeconds;
        pumpData["prevYear"]  = prevYearRuntimeSeconds;
        pumpData["total"]     = totalRuntimeSeconds;

        // Optional small yield after building JSON
        vTaskDelay(1);
        esp_task_wdt_reset();
    }

    // Finally, serialize to string
    String jsonString;
    serializeJson(doc, jsonString);

    // Send data over WebSocket
    ws.textAll("JSON:" + jsonString);
}



/* modified on 12-29-24
void updateAllRuntimes() {
    DateTime currentTime = getCurrentTimeAtomic(); // Use atomic access
    DynamicJsonDocument doc(4096);
    JsonArray data = doc.createNestedArray("data");

    for (int i = 0; i < 10; i++) {
        unsigned long dayRuntimeSeconds = aggregateDailyLogsReport(i, currentTime);
        unsigned long prevDayRuntimeSeconds = aggregatePreviousDailyLogsReport(i, currentTime);
        unsigned long monthRuntimeSeconds = aggregateMonthlyLogsReport(i, currentTime);
        unsigned long prevMonthRuntimeSeconds = aggregatePreviousMonthlyLogsReport(i, currentTime);
        unsigned long yearRuntimeSeconds = aggregateYearlyLogsReport(i, currentTime);
        unsigned long prevYearRuntimeSeconds = aggregatePreviousYearlyLogsReport(i, currentTime);
        unsigned long totalRuntimeSeconds = aggregateDecadeLogsReport(i, currentTime);

        JsonObject pumpData = data.createNestedObject();
        pumpData["pumpIndex"] = i + 1;
        pumpData["day"] = dayRuntimeSeconds;
        pumpData["prevDay"] = prevDayRuntimeSeconds;
        pumpData["month"] = monthRuntimeSeconds;
        pumpData["prevMonth"] = prevMonthRuntimeSeconds;
        pumpData["year"] = yearRuntimeSeconds;
        pumpData["prevYear"] = prevYearRuntimeSeconds;
        pumpData["total"] = totalRuntimeSeconds;

        // Periodically yield to prevent blocking
        if ((i + 1) % 2 == 0) { // Adjust the condition as needed
            vTaskDelay(1);              // Yield to other tasks
            esp_task_wdt_reset();       // Reset the WDT
        }
    }

    String jsonString;
    serializeJson(doc, jsonString);

    // Send data over WebSocket
    ws.textAll("JSON:" + jsonString);
}
*/

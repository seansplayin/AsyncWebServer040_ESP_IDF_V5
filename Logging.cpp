#include "Logging.h"
#include "TimeSync.h"
#include "RTCManager.h"
#include "PumpManager.h"
#include "Config.h"
#include <map>
//#include <SPIFFS.h>
#include <LittleFS.h>
#include <FS.h> // Include the SPIFFS library
#include <RTClib.h>
#include <stdlib.h>

extern DateTime CurrentTime;
extern RTC_DS3231 rtc;  // Use the external 'rtc' declaration
volatile bool Elapsed_Day = false;

extern QueueHandle_t logQueue;

void logPumpEvent(uint8_t pumpIndex, bool isStart, const DateTime &ts) {
  LogEvent ev{ pumpIndex, isStart, ts };
  xQueueSend(logQueue, &ev, portMAX_DELAY);
}

// Helper function to parse datetime strings
DateTime parseDateTime(String datetimeStr);
// Assuming parseDateTimeFromLog() and rtc.now() are properly defined elsewhere
DateTime parseDateTimeFromLog(const String& datetimeStr);



// I don't believe this is used anylonger since setPumpState() was updated to use logPumpEvent();
void startPump(int pumpIndex) {
// Log the start event for the pump
String logMessage = "Pump " + String(pumpIndex + 1) + " START";
logPumpEvent(pumpIndex, "START"); // This function should create a log entry with the event
// Write to Serial Monitor
Serial.println(logMessage);
}
// I don't believe this is used anylonger since setPumpState() was updated to use logPumpEvent();
void stopPump(int pumpIndex) {
// Log the stop event for the pump
String logMessage = "Pump " + String(pumpIndex + 1) + " STOP";
logPumpEvent(pumpIndex, "STOP"); // This function should create a log entry with the event
// Write to Serial Monitor
Serial.println(logMessage);
}


// 05-11-25 New LogPumpEvent function that add pump start or stop commands to the logqueue to be written via a dedicated task TaskLogger instead of inside the PumnpControl task. 
void logPumpEvent(int pumpIndex, const String& event) {
// Construct the filename using the pump index
String filename = "/pump" + String(pumpIndex + 1) + "_Log.txt"; // Assuming pumpIndex is 0-based
// Open the file in append mode
File logFile = LittleFS.open(filename, "a");
if (!logFile) {
Serial.println("[Logging Error] Failed to open " + filename + " for writing");
return;
}// Get the current timestamp from the RTC
String timestamp = getRtcTimeString();
// Construct the log entry
String logEntry = event + " " + timestamp;
// Write the log entry to the file
logFile.println(logEntry);
// Close the file
logFile.close();
Serial.println("Logged " + event + " for Pump " + String(pumpIndex + 1));
}




// used to issue Stop events in pumpX_Log.txt files upon mcu startup to handle stray Start events that are left in the logs from ongoing pump operations when a mcu controller reboot happens.
// Append either “START YYYY-MM-DD hh:mm:ss” or “STOP YYYY-MM-DD hh:mm:ss” to pumpX_Log.txt
/*
void logPumpEvent(uint8_t pumpIndex, bool isStart, const DateTime &ts) {
  // build “/pump1_Log.txt”, “/pump2_Log.txt”, etc.
  String path = String("/pump") + pumpIndex + "_Log.txt";

  File f = LittleFS.open(path, FILE_APPEND);
  if (!f) {
    Serial.printf("[Logging Error] Failed to open %s for writing\n", path.c_str());
    return;
  }

  // write the same format you already have: EVENT<space>YYYY-MM-DD hh:mm:ss<newline>
  f.print(isStart ? "START " : "STOP ");
  char buf[32];
  snprintf(buf, sizeof(buf),
           "%04u-%02u-%02u %02u:%02u:%02u\n",
           ts.year(), ts.month(), ts.day(),
           ts.hour(), ts.minute(), ts.second());
  f.print(buf);

  f.close();
}
*/


//********List files in the LittleFS********
void listAllFiles() {
File root = LittleFS.open("/");
File file = root.openNextFile();
Serial.println("Files stored in LittleFS:");
while(file){
Serial.println(file.name());
file = root.openNextFile();
}}
//********Read Files in the LittleFS********
void readAndPrintLogFile(const String& filename) {
String fullPath = "/" + filename; // Ensure it starts with a '/'
File logFile = LittleFS.open(fullPath, "r");
if (!logFile) {
Serial.println("Failed to open " + fullPath + " for reading");
return;
}
Serial.println("Contents of " + fullPath + ":");
while (logFile.available()) {
Serial.println(logFile.readStringUntil('\n'));
}
logFile.close();
}
//********This section is for managing the logs********
unsigned long extractTimestamp(const String& line) {
// Example implementation, extract and convert the timestamp from the line
// Assume the timestamp is at the beginning of the line followed by a space
int index = line.indexOf(' ');
if (index != -1) {
String timestampStr = line.substring(0, index);
// Convert the extracted part of the line to an unsigned long
// This is just an example; the actual conversion depends on your timestamp format
return timestampStr.toInt();
}
return 0; // Return 0 or an appropriate error value if extraction fails
}
// Helper function to get current month as a string (e.g., "January")
String getCurrentMonthString() {
DateTime now = rtc.now(); // Assuming you have an RTC object named rtc
char monthName[12];
snprintf(monthName, sizeof(monthName), "%04d-%02d", now.year(), now.month());
return String(monthName);
}
// Logging.cpp
unsigned long extractRuntimeFromLogLine(String line) {
// Find the position of "Total Runtime: " in the line
int start = line.indexOf("Total Runtime: ") + 15;
if (start != -1) {
// Extract the substring from this position to the end, excluding " seconds"
int end = line.lastIndexOf(" seconds");
if (end > start) {
String runtimeStr = line.substring(start, end);
return runtimeStr.toInt(); // Convert this substring to an unsigned long and return
}}
return 0; // If parsing fails, return 0
}
// Helper function to parse datetime string and return a DateTime object
DateTime parseDateTimeFromLog(const String& datetimeStr) {
// Parses datetime string in "YYYY-MM-DD HH:MM:SS" format and returns a DateTime object
int year = datetimeStr.substring(0, 4).toInt();
int month = datetimeStr.substring(5, 7).toInt();
int day = datetimeStr.substring(8, 10).toInt();
int hour = datetimeStr.substring(11, 13).toInt();
int minute = datetimeStr.substring(14, 16).toInt();
int second = datetimeStr.substring(17, 19).toInt();
return DateTime(year, month, day, hour, minute, second);
}
unsigned long calculateTotalRuntime(const String& logFilename) {
File logFile = LittleFS.open(logFilename, "r");
if (!logFile) {
Serial.println("Failed to open log file for reading: " + logFilename);
return 0;
}
unsigned long totalRuntime = 0;
DateTime lastStartTime;
bool isPumpRunning = false;
while (logFile.available()) {
String line = logFile.readStringUntil('\n');
// Check for START or STOP events and parse the datetime
if (line.startsWith("START")) {
String timestampStr = line.substring(6); // Adjust based on your log format
lastStartTime = parseDateTimeFromLog(timestampStr);
isPumpRunning = true;
} else if (line.startsWith("STOP") && isPumpRunning) {
String timestampStr = line.substring(5); // Adjust based on your log format
DateTime stopTime = parseDateTimeFromLog(timestampStr);
totalRuntime += (stopTime.unixtime() - lastStartTime.unixtime());
isPumpRunning = false;
}}
logFile.close();
return totalRuntime;
}

void aggregatePumptoDailyLogs(int pumpIndex) {
    String logFilename = "/pump" + String(pumpIndex + 1) + "_Log.txt";
    String dailyLogFilename = "/pump" + String(pumpIndex + 1) + "_Daily.txt";

    // Load existing daily runtimes
    std::map<String, unsigned long> dailyRuntimeMap;
    {
        File dailyLogFile = LittleFS.open(dailyLogFilename, "r");
        if (dailyLogFile) {
            while (dailyLogFile.available()) {
                String line = dailyLogFile.readStringUntil('\n');
                int dateEnd = line.indexOf(" Total Runtime: ");
                if (dateEnd != -1) {
                    String date = line.substring(0, dateEnd);
                    int runtimePos = line.indexOf("Total Runtime: ") + 15;
                    int secondsPos = line.indexOf(" seconds", runtimePos);
if (runtimePos != -1 && secondsPos != -1) {
    String runtimeStr = line.substring(runtimePos, secondsPos);
    unsigned long runtimeVal = strtoul(runtimeStr.c_str(), NULL, 10);
    dailyRuntimeMap[date] = runtimeVal; // store or overwrite the runtime for that date


                    }
                }
            }
            dailyLogFile.close();
        }
    }

    File logFile = LittleFS.open(logFilename, "r");
    if (!logFile) {
        Serial.println("No log file for pump " + String(pumpIndex + 1));
        return; // No events to aggregate
    }

    DateTime lastStartTime;
    bool isPumpRunning = false;

    // We'll accumulate runtime from START to STOP, attributing to STOP date
    while (logFile.available()) {
        String line = logFile.readStringUntil('\n');
        if (line.startsWith("START ")) {
            lastStartTime = parseDateTimeFromLog(line.substring(6));
            isPumpRunning = true;
        } else if (line.startsWith("STOP ") && isPumpRunning) {
            DateTime stopTime = parseDateTimeFromLog(line.substring(5));
            unsigned long runTime = stopTime.unixtime() - lastStartTime.unixtime();
            // Attribute runtime to the STOP event's date
            String stopDate = line.substring(5, 15); // "YYYY-MM-DD"
            dailyRuntimeMap[stopDate] += runTime;
            isPumpRunning = false;
        }
    }
    logFile.close();

    // Now handle the scenario if the pump is still running at aggregation time
    if (isPumpRunning) {
        // The pump did not STOP before aggregation time
        // Let's define dayBoundary as midnight of the current day
        // CurrentTime is presumably just after midnight (e.g. 00:01)
        DateTime aggregationTime = CurrentTime;
        DateTime dayBoundary(aggregationTime.year(), aggregationTime.month(), aggregationTime.day(), 0, 0, 0);

        // The runtime from lastStartTime to dayBoundary belongs to the previous day
        DateTime yesterday = dayBoundary - TimeSpan(1, 0, 0, 0);
        char yesterdayBuffer[11];
        snprintf(yesterdayBuffer, sizeof(yesterdayBuffer), "%04d-%02d-%02d", yesterday.year(), yesterday.month(), yesterday.day());
        String yesterdayDateISO = String(yesterdayBuffer);

        unsigned long runTime = dayBoundary.unixtime() - lastStartTime.unixtime();
        dailyRuntimeMap[yesterdayDateISO] += runTime;

        // After accounting for that runtime, we need to rewrite the log:
        // Start fresh for the new day with a START event at midnight
        File newLog = LittleFS.open(logFilename, "w");
        if (newLog) {
            // Write a START event at midnight of the current day
            char buffer[32];
            snprintf(buffer, sizeof(buffer), "START %04d-%02d-%02d %02d:%02d:%02d",
                     dayBoundary.year(), dayBoundary.month(), dayBoundary.day(),
                     dayBoundary.hour(), dayBoundary.minute(), dayBoundary.second());
            newLog.println(buffer);
            newLog.close();
        }
    } else {
        // If pump not running, clear the log file
        LittleFS.remove(logFilename);
    }

    // Rewrite the daily log file with updated runtimes
    {
        File dailyLogFile = LittleFS.open(dailyLogFilename, "w");
        if (dailyLogFile) {
            for (const auto& entry : dailyRuntimeMap) {
                dailyLogFile.printf("%s Total Runtime: %lu seconds\n", entry.first.c_str(), entry.second);
            }
            dailyLogFile.close();
        }
    }

    Serial.println("Aggregation complete for pump " + String(pumpIndex + 1));
}


unsigned long calculateTotalMonthlyRuntime(const String& dailyLogFilename) {
File dailyLogFile = LittleFS.open(dailyLogFilename, "r");
if (!dailyLogFile) {
Serial.println("Failed to open daily log file for reading: " + dailyLogFilename);
return 0;
}
unsigned long totalMonthlyRuntime = 0;
while (dailyLogFile.available()) {
String line = dailyLogFile.readStringUntil('\n');
// Assuming the line format is "YYYY-MM-DD Total Runtime: XXX seconds"
int start = line.indexOf("Total Runtime: ") + 15;
int end = line.lastIndexOf(" seconds");
if (start != -1 && end != -1 && end > start) {
String runtimeStr = line.substring(start, end);
totalMonthlyRuntime += runtimeStr.toInt();
}}
dailyLogFile.close();
return totalMonthlyRuntime;
}

void aggregateDailyToMonthlyLogs(int pumpIndex)
{
    String dailyLogFilename = "/pump" + String(pumpIndex + 1) + "_Daily.txt";
    String monthlyLogFilename = "/pump" + String(pumpIndex + 1) + "_Monthly.txt";

    // 1) Sum daily logs into totalMonthlyRuntime
    unsigned long totalMonthlyRuntime = calculateTotalMonthlyRuntime(dailyLogFilename);

    // 2) Figure out which month to label: *last* month, not current
    DateTime now = rtc.now();
    int year  = now.year();
    int month = now.month() - 1; 
    if (month < 1) {
        month = 12;
        year--;
    }

    // Build the "YYYY-MM" string for last month
    char prevMonthStr[8];
    snprintf(prevMonthStr, sizeof(prevMonthStr), "%04d-%02d", year, month);
    String previousMonth = String(prevMonthStr);

    // 3) Read existing monthly file for that pump
    bool monthExists = false;
    unsigned long existingRuntime = 0;
    String updatedContents;

    if (LittleFS.exists(monthlyLogFilename)) {
        File monthlyLogFile = LittleFS.open(monthlyLogFilename, "r");
        while (monthlyLogFile.available()) {
            String line = monthlyLogFile.readStringUntil('\n');
            if (line.startsWith(previousMonth)) {
                // parse existing line to get the old runtime
                int startPos = line.indexOf("Total Runtime: ") + 15;
                int endPos   = line.indexOf(" seconds", startPos);
                if (startPos > 0 && endPos > startPos) {
                    existingRuntime = line.substring(startPos, endPos).toInt();
                }
                monthExists = true;
            } else {
                updatedContents += line + "\n"; // keep other months
            }
        }
        monthlyLogFile.close();
    }

    // 4) Combine old + new runtime
    if (monthExists) {
        totalMonthlyRuntime += existingRuntime;
    }

    // 5) Add or update the previousMonth line
    updatedContents += previousMonth + " Total Runtime: " + String(totalMonthlyRuntime) + " seconds\n";

    // 6) Write it back
    File monthlyLogFile = LittleFS.open(monthlyLogFilename, "w");
    if (monthlyLogFile) {
        monthlyLogFile.print(updatedContents);
        monthlyLogFile.close();
    }
    else {
        Serial.println("Failed to open " + monthlyLogFilename + " for writing");
    }

    // 7) Clear daily file
    if (LittleFS.remove(dailyLogFilename)) {
        Serial.println("Daily log file cleared.");
    } else {
        Serial.println("Failed to clear daily log file.");
    }
}


/* modified on 12-30-24
void aggregateDailyToMonthlyLogs(int pumpIndex) {
String dailyLogFilename = "/pump" + String(pumpIndex + 1) + "_Daily.txt";
String monthlyLogFilename = "/pump" + String(pumpIndex + 1) + "_Monthly.txt";
unsigned long totalMonthlyRuntime = calculateTotalMonthlyRuntime(dailyLogFilename);
String currentMonth = getCurrentMonthString(); // Ensure this returns "YYYY-MM"
bool monthExists = false;
unsigned long existingRuntime = 0;
String updatedContents = "";
// Check if the monthly log file exists
if (LittleFS.exists(monthlyLogFilename)) {
Serial.println("Monthly log file exists. Reading...");
File monthlyLogFile = LittleFS.open(monthlyLogFilename, "r");
while (monthlyLogFile.available()) {
String line = monthlyLogFile.readStringUntil('\n');
if (line.startsWith(currentMonth)) {
int spaceIndex = line.indexOf("Total Runtime: ") + 15;

existingRuntime = line.substring(spaceIndex, line.indexOf(" seconds")).toInt();
monthExists = true;
} else {
updatedContents += line + "\n"; // Keep other months' data
}}
monthlyLogFile.close();
} else {
Serial.println("Monthly log file does not exist. Will create a new one.");
}
// Add new runtime to existing or create entry for current month
if (monthExists) {
totalMonthlyRuntime += existingRuntime;
}
updatedContents += currentMonth + " Total Runtime: " + totalMonthlyRuntime + " seconds\n";
// Write updated contents back to the monthly log file
File monthlyLogFile = LittleFS.open(monthlyLogFilename, "w");
if (monthlyLogFile) {
monthlyLogFile.print(updatedContents);
monthlyLogFile.close();
Serial.println("Monthly log file updated.");
} else {
Serial.println("Failed to open monthly log file for writing.");
}
// Clear the daily log file after updating the monthly log
if (LittleFS.remove(dailyLogFilename)) {
Serial.println("Daily log file cleared.");
} else {
Serial.println("Failed to clear daily log file.");
}}
*/

unsigned long calculateTotalYearlyRuntime(const String& yearlyLogFilename) {
File yearlyLogFile = LittleFS.open(yearlyLogFilename, "r");
if (!yearlyLogFile) {
Serial.println("Failed to open yearly log file for reading: " + yearlyLogFilename);
return 0;
}
unsigned long totalYearlyRuntime = 0;
while (yearlyLogFile.available()) {
String line = yearlyLogFile.readStringUntil('\n');
// Use the existing `extractRuntimeFromLogLine` function
totalYearlyRuntime += extractRuntimeFromLogLine(line);
}
yearlyLogFile.close();
return totalYearlyRuntime;
}

void aggregateMonthlyToYearlyLogs(int pumpIndex) {
    // 1) Reintroduce these paths (the lines missing from your snippet):
    String monthlyLogFilename = "/pump" + String(pumpIndex + 1) + "_Monthly.txt";
    String yearlyLogFilename  = "/pump" + String(pumpIndex + 1) + "_Yearly.txt";

    // 2) Sum the monthly logs to get totalYearlyRuntime
    unsigned long totalYearlyRuntime = calculateTotalYearlyRuntime(monthlyLogFilename);

    // 3) Decide whether we label the currentYear or (currentYear - 1) if month == 1
    DateTime now = rtc.now();  // or however you get the current RTC date/time
    int year = now.year();
    if (now.month() == 1) {
        // It's January, so label *last* year (the one just ended)
        year = year - 1;
    }

    // Convert the final year into a string
    String labelYear = String(year);

    bool yearExists = false;
    unsigned long existingRuntime = 0;
    String updatedContents;

    // 4) Read existing lines from the yearly file
    File yearlyLogFile = LittleFS.open(yearlyLogFilename, "r");
    if (yearlyLogFile) {
        while (yearlyLogFile.available()) {
            String line = yearlyLogFile.readStringUntil('\n');
            if (line.startsWith(labelYear)) {
                int start = line.indexOf("Total Runtime: ") + 15;
                int end   = line.indexOf(" seconds", start);
                if (start > 0 && end > start) {
                    existingRuntime = line.substring(start, end).toInt();
                }
                yearExists = true;
            } else {
                // Keep other lines from older/future years
                updatedContents += line + "\n";
            }
        }
        yearlyLogFile.close();
    }

    // 5) Combine old + new runtime
    totalYearlyRuntime += existingRuntime;

    // 6) Add or update the line for labelYear
    // e.g. "2023 Total Runtime: 1234 seconds"
    updatedContents += labelYear + " Total Runtime: " + String(totalYearlyRuntime) + " seconds\n";

    // 7) Overwrite the file
    yearlyLogFile = LittleFS.open(yearlyLogFilename, "w");
    if (!yearlyLogFile) {
        Serial.println("Failed to open yearly log file for writing.");
        return;
    }
    yearlyLogFile.print(updatedContents);
    yearlyLogFile.close();

    // 8) Optionally clear the monthly log file
    if (LittleFS.remove(monthlyLogFilename)) {
        Serial.println("Cleared monthly log file.");
    } else {
        Serial.println("Failed to clear monthly log file.");
    }

    Serial.println("Aggregated monthly logs to yearly log for pump " + String(pumpIndex + 1));
}



/* reworked on 12-30-24
void aggregateMonthlyToYearlyLogs(int pumpIndex) {
String monthlyLogFilename = "/pump" + String(pumpIndex + 1) + "_Monthly.txt";
String yearlyLogFilename = "/pump" + String(pumpIndex + 1) + "_Yearly.txt";
unsigned long totalYearlyRuntime = calculateTotalYearlyRuntime(monthlyLogFilename);
String currentYear = String(getCurrentYear());
bool yearExists = false;
unsigned long existingRuntime = 0;
String updatedContents = "";
// Open the yearly log file for reading. If it doesn't exist, it's okay.
File yearlyLogFile = LittleFS.open(yearlyLogFilename, "r");
if (yearlyLogFile) {
while (yearlyLogFile.available()) {
String line = yearlyLogFile.readStringUntil('\n');
if (line.startsWith(currentYear)) {
int spaceIndex = line.indexOf("Total Runtime: ") + 15;
existingRuntime = line.substring(spaceIndex, line.indexOf(" seconds")).toInt();
yearExists = true;
} else {
updatedContents += line + "\n";
}}
yearlyLogFile.close();
} if (yearExists) {
totalYearlyRuntime += existingRuntime; } updatedContents += currentYear + " Total Runtime: " + totalYearlyRuntime + " seconds\n";
// Overwrite the yearly log file with new contents
yearlyLogFile = LittleFS.open(yearlyLogFilename, "w");
if (!yearlyLogFile) {
Serial.println("Failed to open yearly log file for writing.");
return; }    yearlyLogFile.print(updatedContents);
yearlyLogFile.close();
// Optionally clear the monthly log file
if (LittleFS.remove(monthlyLogFilename)) {
Serial.println("Cleared monthly log file.");
} else {Serial.println("Failed to clear monthly log file.");
}Serial.println("Aggregated monthly logs to yearly log for pump " + String(pumpIndex + 1) + ".");
}
*/

void performLogAggregation() {
// Aggregate daily logs for each pump
for (int i = 0; i < 10; i++) {
aggregatePumptoDailyLogs(i);
}
String currentDate = getCurrentDateStringMDY();
// Extract month and day from the current date string
int month = currentDate.substring(0, 2).toInt();
int day = currentDate.substring(3, 5).toInt();
// Check if it's the first day of any month
if (day == 1) {
// It's the first day of a month, aggregate daily to monthly logs for each pump
for (int i = 0; i < 10; i++) {
aggregateDailyToMonthlyLogs(i);
}
// Additionally, check if it's the first day of the year (January 1st)
if (month == 1) {
// It's the first day of the year, aggregate monthly to yearly logs for each pump
for (int i = 0; i < 10; i++) {
aggregateMonthlyToYearlyLogs(i);
}}}}
void setElapsed_Day() {
if (!Elapsed_Day) { // Check if Elapsed_Day is false
Elapsed_Day = true;
Serial.println("Elapsed_Day flag set to true");
} }
void setperformLogAggregation() {
if (Elapsed_Day) { // Check if Elapsed_Day is true
performLogAggregation();
Elapsed_Day = false;
Serial.println("Log aggregation performed and Elapsed_Day flag reset");
}}
void checkTimeAndAct() {
if (CurrentTime.hour() == 23 && CurrentTime.minute() == 59) {
setElapsed_Day();  
} 
if (CurrentTime.hour() == 00 && CurrentTime.minute() == 01) {
setperformLogAggregation();   
}}

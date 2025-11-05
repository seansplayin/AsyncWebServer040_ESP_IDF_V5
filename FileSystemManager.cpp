#include "FileSystemManager.h"
#include "Logging.h" // Assuming logMessage() is declared here
#include "Config.h"
#include <LittleFS.h>
#include <RTClib.h>     // for DateTime
#include "RTCManager.h" 


void LittleFSformat()  {
if (LittleFS.format()) {
Serial.println("Formatting LittleFS succeeded. Attempting to mount again...");
if (LittleFS.begin()) {
Serial.println("LittleFS mounted successfully after formatting.");
} else { Serial.println("Mounting LittleFS failed even after formatting.");
}} else {
Serial.println("Formatting LittleFS failed.");
}}
void initializeFileSystem() {
// Attempt to mount LittleFS. If fail, provide instructions for manual formatting.
Serial.println("Attempting to mount LittleFS file system.");
if (!LittleFS.begin()) {
Serial.println("Mounting LittleFS failed. If you wish to format the filesystem to LittleFS,");
Serial.println("uncomment the 'LittleFS.format()' line in the 'initializeFileSystem()' function");
Serial.println("in the FileSystemManager.cpp file and re-upload your sketch.");
// Uncomment the next line to enable formatting LittleFS automatically. Use with caution.
//LittleFSformat();
return; // Exit the function since mounting failed
} Serial.println("LittleFS mounted successfully.");
}



// Function definition
File openLogFile(const String& filename, const char* mode) {
    if (!LittleFS.exists(filename)) {
        // Optionally, you can enable this message
        // Serial.println("File does not exist: " + filename);
        return File(); // Return an empty File object
    }
    File file = LittleFS.open(filename, mode);
    if (!file) {
        Serial.println("Failed to open " + filename + " for reading.");
    }
    return file;
}


void closeAllOpenPumpLogs() {
  DateTime now = getCurrentTimeAtomic();   // must be after initNTP or your RTC is set
  for (uint8_t i = 1; i <= numPumps; ++i) {
    logPumpEvent(i, /*isStart=*/false, now);
  }
}

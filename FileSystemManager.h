#ifndef FILESYSTEMMANAGER_H
#define FILESYSTEMMANAGER_H
#include <FS.h>
#include <Arduino.h>


#include <RTClib.h>
#include <LittleFS.h>



void initializeFileSystem();

// Function declaration
File openLogFile(const String& filename, const char* mode);

void closeAllOpenPumpLogs();

#endif // FILESYSTEMMANAGER_H

#ifndef RTCMANAGER_H
#define RTCMANAGER_H
#include "Config.h"
#include <RTClib.h>
extern DateTime CurrentTime; // Declaration for global access
void setupRTC();
DateTime getCurrentTime();
DateTime getCurrentTimeAtomic();
void printCurrentTime();
void adjustTime(const DateTime& dt);
String getCurrentDateString();
String getRtcTimeString();
int getCurrentYear();
String getCurrentDateStringMDY();
void refreshCurrentTime();
extern RTC_DS3231 rtc;
void dateTimeTicker();
void broadcastCurrentTime();
#endif // RTCMANAGER_H

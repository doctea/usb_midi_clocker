// Desktop sim: the parts of the Time library the clocker uses, from the PC clock.
#pragma once

#include <ctime>

typedef time_t (*getExternalTime)();

inline void setSyncProvider(getExternalTime) {}
inline time_t now() { return time(nullptr); }

inline struct tm desktop_local_time(time_t moment) {
	struct tm parts = {};
	localtime_s(&parts, &moment);
	return parts;
}
inline int year() { return desktop_local_time(now()).tm_year + 1900; }
inline int month() { return desktop_local_time(now()).tm_mon + 1; }
inline int day() { return desktop_local_time(now()).tm_mday; }
inline int hour() { return desktop_local_time(now()).tm_hour; }
inline int minute() { return desktop_local_time(now()).tm_min; }
inline int second() { return desktop_local_time(now()).tm_sec; }
inline int weekday() { return desktop_local_time(now()).tm_wday + 1; }
inline int year(time_t moment) { return desktop_local_time(moment).tm_year + 1900; }
inline int month(time_t moment) { return desktop_local_time(moment).tm_mon + 1; }
inline int day(time_t moment) { return desktop_local_time(moment).tm_mday; }
inline int hour(time_t moment) { return desktop_local_time(moment).tm_hour; }
inline int minute(time_t moment) { return desktop_local_time(moment).tm_min; }
inline int second(time_t moment) { return desktop_local_time(moment).tm_sec; }

enum timeStatus_t { timeNotSet, timeNeedsSync, timeSet };
inline timeStatus_t timeStatus() { return timeSet; }

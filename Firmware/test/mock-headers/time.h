#pragma once

struct tm { int tm_sec, tm_min, tm_hour, tm_mday, tm_mon, tm_year, tm_wday, tm_yday; };

inline void configTzTime(const char*, const char*) {}
inline bool getLocalTime(struct tm* ti) { return true; }

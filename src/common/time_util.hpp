#pragma once
#include <ctime>
#include <string>

namespace cg {

// 時刻を、パソコンの現在地の時刻で、文字にする(例: format_time(t, "%Y-%m-%d %H:%M:%S"))
std::string format_time(std::time_t t, const char* format);

}  // namespace cg

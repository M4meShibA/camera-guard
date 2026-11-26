#include "common/time_util.hpp"

namespace cg {

std::string format_time(std::time_t t, const char* format) {
    std::tm tm_local{};
#ifdef _WIN32
    localtime_s(&tm_local, &t);
#else
    localtime_r(&t, &tm_local);
#endif
    char buffer[64];
    const std::size_t n = std::strftime(buffer, sizeof(buffer), format, &tm_local);
    return std::string(buffer, n);
}

}  // namespace cg

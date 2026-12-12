#include "gmc/core/Log.hpp"
#include <string>
#if defined(__ANDROID__) || defined(GMC_ANDROID)
#include <android/log.h>
#else
#include <iostream>
#endif
namespace gmc {
void Log::Write(LogLevel level,std::string_view message) noexcept {
#if defined(__ANDROID__) || defined(GMC_ANDROID)
    int priority=ANDROID_LOG_INFO;
    if(level==LogLevel::Warning)priority=ANDROID_LOG_WARN;
    if(level==LogLevel::Error)priority=ANDROID_LOG_ERROR;
    const std::string copy(message);__android_log_write(priority,"GMC",copy.c_str());
#else
    const char* tag=level==LogLevel::Info?"INFO":level==LogLevel::Warning?"WARN":"ERROR";
    std::clog<<"[GMC]["<<tag<<"] "<<message<<'\n';
#endif
}
}

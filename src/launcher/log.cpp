// The launcher's log: a few lines in launcher.log beside the game's own log, written at once.

#include <platform/log.h>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <algorithm>

namespace pf
{

namespace
{
FILE* s_file = nullptr;
#ifdef DEV_TOOLS
LogTap s_tap = nullptr;
#endif

void write(const char* level, const char* fmt, va_list args)
{
#ifdef DEV_TOOLS
    if (LogTap tap = s_tap)
    {
        char line[1024];
        va_list copy;
        va_copy(copy, args);
        const int prefix = snprintf(line, sizeof(line), "%s", level);
        const int body = vsnprintf(line + prefix, sizeof(line) - size_t(prefix), fmt, copy);
        va_end(copy);
        if (body >= 0)
            tap(line, unsigned(std::min<size_t>(sizeof(line) - 1, size_t(prefix + body))));
    }
#endif
    if (!s_file)
        return;
    fputs(level, s_file);
    vfprintf(s_file, fmt, args);
    fputc('\n', s_file);
    fflush(s_file);
}
}

void logInit(const char* logFilePath)
{
    s_file = fopen(logFilePath, "w");
}

void logShutdown()
{
    if (s_file)
        fclose(s_file);
    s_file = nullptr;
}

void logInfo(const char* fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    write("[info] ", fmt, args);
    va_end(args);
}

void logError(const char* fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    write("[error] ", fmt, args);
    va_end(args);
}

void logDebug(const char*, ...)
{
}

#ifdef DEV_TOOLS
void logSetTap(LogTap tap)
{
    s_tap = tap;
}
#endif

}

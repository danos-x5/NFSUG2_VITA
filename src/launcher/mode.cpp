#include "mode.h"

namespace ug2 { namespace launcher {

namespace
{

Mode named(const std::string& name)
{
    if (name == "config")
        return Mode::Config;
    if (name == "mods")
        return Mode::Mods;
#ifdef NFSU_UPDATER
    if (name == "update")
        return Mode::Update;
    if (name == "updated")
        return Mode::Updated;
#endif
    return Mode::Unknown;
}

std::string word(const std::string& text, size_t at)
{
    size_t end = at;
    while (end < text.size() && ((text[end] >= 'a' && text[end] <= 'z') || (text[end] >= '0' && text[end] <= '9')))
        ++end;
    return text.substr(at, end - at);
}

}

Mode parseMode(const std::string& liveArea, const std::string& appParam)
{
    for (size_t at = liveArea.find('-'); at != std::string::npos; at = liveArea.find('-', at + 1))
    {
        if (at == 0 || liveArea[at - 1] == ' ' || liveArea[at - 1] == ':')
            return named(word(liveArea, at + 1));
    }
    const size_t param = appParam.find("param=");
    if (param != std::string::npos && (param == 0 || appParam[param - 1] == '&' || appParam[param - 1] == '?'))
        return named(word(appParam, param + 6));
    return liveArea.empty() && appParam.empty() ? Mode::Game : Mode::Unknown;
}

cfgui::Tab settingsTab(Mode mode)
{
    return mode == Mode::Update ? cfgui::Tab::Update : mode == Mode::Mods ? cfgui::Tab::Mods : cfgui::Tab::Config;
}

const char* modeName(Mode mode)
{
    static const char* const Names[] = { "game", "config", "mods", "update", "updated", "unknown" };
    return Names[int(mode)];
}

}}

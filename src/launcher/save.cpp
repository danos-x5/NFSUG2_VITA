// The manager's Save: the cfg and the mods' ini files.

#include "save.h"
#include "mods_edit.h"
#include "../updater/power_lock.h"
#include <platform/log.h>
#include <cstdio>
#include <set>
#include <sys/stat.h>

namespace ug2 { namespace launcher {

bool save(const cfgui::Configurator& ui, const std::string& configPath, pf::cfgfile::FileState configState,
          const std::string& gameFolder, std::string* error)
{
    PowerHold hold;
    std::string first;
    auto failed = [&](const std::string& line) {
        pf::logError("launcher: %s", line.c_str());
        if (first.empty())
            first = line;
    };
    const bool unreadable = configState == pf::cfgfile::FileState::Unreadable;
    if ((unreadable || !ui.configChanges().empty()) && !pf::cfgfile::writeFile(configPath.c_str(), ui.savedConfig()))
        failed("writing " + configPath + " failed");
    if (!ui.registryChanges().empty())
    {
        const std::string path = gameFolder + "/registry.txt";
        std::string current;
        if (pf::cfgfile::readText(path.c_str(), &current) == pf::cfgfile::FileState::Unreadable)
            failed(path + " is unreadable, its settings are not saved");
        else if (!pf::cfgfile::writeFile(path.c_str(), ui.savedRegistry()))
            failed("writing " + path + " failed");
    }
    std::set<std::string> rewritten;
    for (int i = 0; i < ui.modCount(); ++i)
    {
        const cfgui::ModView& view = ui.modView(i);
        if (view.fileState != pf::cfgfile::FileState::Unreadable || rewritten.count(view.file))
            continue;
        rewritten.insert(view.file);
        remove(view.file.c_str());
        std::vector<mods::ini::Line> lines;
        const mods::Mod* src = nullptr;
        for (int k = 0; k < ui.modCount(); ++k)
        {
            const cfgui::ModView& feature = ui.modView(k);
            if (feature.file != view.file || feature.id < 0)
                continue;
            const mods::Feature& mod = mods::get(mods::Id(feature.id));
            src = &mods::source(mod.source);
            lines.push_back({ mods::def(mod).section, mods::def(mod).key, ui.modValue(k), mod.comment });
        }
        if (src && (!mods::writeFresh(*src, view.file, nullptr, nullptr, "") || !mods::ini::set(view.file, lines)))
            failed("writing " + view.file + " failed");
        pf::logInfo("launcher: %s was unreadable and is written fresh", view.file.c_str());
    }
    for (int i = 0; i < ui.modCount(); ++i)
    {
        const cfgui::ModView& view = ui.modView(i);
        if (view.id >= 0 && ui.modChanged(i) && !rewritten.count(view.file) &&
            !mods::save(mods::get(mods::Id(view.id)), gameFolder, ui.modValue(i)))
            failed("writing " + view.file + " failed");
    }
    pf::logInfo("launcher: saved %d changes%s", ui.changeCount(), first.empty() ? "" : " (with errors)");
    if (error)
        *error = first;
    return first.empty();
}

}}

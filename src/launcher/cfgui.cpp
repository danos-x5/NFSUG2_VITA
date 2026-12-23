// State of Settings (the configurator, with its Update tab) and the start-up screen; drawing is in cfgui_draw.cpp.

#include "cfgui.h"
#include "language.h"
#include "../roam/username.h"
#include "../roam/xyzphrase.h"
#include "../updater/power_lock.h"
#include <platform/regfile.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <strings.h>

namespace ug2 { namespace cfgui {

using pf::Setting;
using pf::SettingType;

namespace
{

const uint64_t RepeatDelayUs = 400000;
const uint64_t RepeatEveryUs = 70000;
const uint32_t Directions[4] = { BtnUp, BtnDown, BtnLeft, BtnRight };

bool belowMin(const Setting& s, const std::string& value)
{
    return ((s.flags & pf::SettingOff) && value == "off") || ((s.flags & pf::SettingAuto) && value == "auto");
}

}

std::string formatModValue(double value)
{
    char text[32];
    snprintf(text, sizeof text, "%g", value);
    return text;
}

std::string resetOf(const ModView& view)
{
    return view.vanillaChoice ? view.reset : view.reset.empty() ? "0" : view.reset;
}

std::string steppedValue(const ModView& view, const std::string& value, int direction, int steps)
{
    const double now = atof(value.c_str());
    if (view.kind == ModKind::Enum)
    {
        const int count = int(view.max - view.min) + 1;
        const int at = int(std::lround(now - view.min));
        const int from = at < 0 || at >= count ? (direction > 0 ? -1 : count) : at;
        return formatModValue(view.min + ((from + direction) % count + count) % count);
    }
    if (view.vanillaChoice && value.empty())
        return direction > 0 ? formatModValue(view.min) : value;
    double next = now + double(direction) * steps * view.step;
    if (view.kind == ModKind::Float)
        next = std::round(next / view.step) * view.step;
    if (view.vanillaChoice && next < view.min)
        return std::string();
    return formatModValue(std::min(view.max, std::max(view.min, next)));
}

std::string shownModValue(const ModView& view, const std::string& value)
{
    if (view.vanillaChoice && value.empty())
        return "Vanilla";
    if (view.kind == ModKind::Bool)
        return value == "0" ? "off" : "on";
    if (view.kind == ModKind::Enum)
    {
        const double at = atof(value.c_str()) - view.min;
        if (at >= 0 && at < double(view.labels.size()) && at == std::floor(at))
            return view.labels[size_t(at)];
    }
    return value;
}

std::string vanillaNote(const ModView& view, const std::string& value)
{
    if (view.own)
        return std::string();
    if (value == view.vanilla)
        return "(vanilla)";
    return view.kind == ModKind::Bool ? std::string() : "vanilla " + shownModValue(view, view.vanilla);
}

std::string valueOf(const Setting& s, const std::string& cfgText)
{
    std::string raw;
    if (!pf::cfgfile::find(cfgText, s.key, &raw))
        return pf::defaultText(s);
    switch (s.type)
    {
    case SettingType::Bool:
    {
        bool on = false;
        return pf::cfgfile::parseBool(raw.c_str(), &on) ? (on ? "on" : "off") : raw;
    }
    case SettingType::Int:
    {
        int n = 0;
        if (belowMin(s, raw))
            return raw;
        return pf::cfgfile::parseInt(raw.c_str(), &n) ? std::to_string(n) : raw;
    }
    case SettingType::Enum:
    {
        const int index = pf::enumIndex(s, raw.c_str());
        return index >= 0 ? pf::enumName(s, index) : raw;
    }
    case SettingType::String:
        return raw;
    }
    return raw;
}

const char RegistryPath[] = "HKEY_LOCAL_MACHINE\\Software\\EA Games\\Need for Speed Underground 2";

std::string registryValueOf(const Setting& s, const std::string& registryText)
{
    std::string raw;
    if (strcmp(s.key, "language") == 0 && pf::regfile::findString(registryText, RegistryPath, "Language", &raw))
        return ug2::language::optionOf(raw);
    return pf::defaultText(s);
}

bool atDefault(const Setting& s, const std::string& value)
{
    return value == pf::defaultText(s);
}

Configurator::Configurator(const std::string& cfgText, const std::vector<ModView>& mods, const char* version,
                           const std::string& registryText)
    :   m_cfgText(cfgText), m_registryText(registryText), m_version(version ? version : "")
{
    int count = 0;
    const Setting* table = pf::settingsTable(&count);
    for (int g = 0; g < int(pf::SettingGroup::Count); ++g)
    {
        bool heading = false;
        for (int i = 0; i < count; ++i)
        {
            const Setting& s = table[i];
            if (int(s.group) != g || !pf::settingReadInThisBuild(s) || (s.flags & (pf::SettingInGame | pf::SettingCfgOnly)))
                continue;
            if (!heading)
            {
                m_rows.push_back(Row{ nullptr, s.group, std::string(), std::string() });
                heading = true;
            }
            const std::string value = (s.flags & pf::SettingRegistry) ? registryValueOf(s, registryText) : valueOf(s, cfgText);
            m_rows.push_back(Row{ &s, s.group, value, value });
        }
    }
    for (const ModView& view : mods)
    {
        const std::string initial = view.kind == ModKind::Bool ? (view.enabled ? "1" : "0") : view.value;
        m_mods.push_back(Mod{ view, initial, initial });
    }
    rebuild();
    for (int t = 0; t < TabCount; ++t)
    {
        m_tab = Tab(t);
        m_selection[t] = firstSelectable(0, 1);
    }
    m_tab = Tab::Mods;
}

Configurator::~Configurator()
{
    lockPower(false);
}

void Configurator::lockPower(bool lock)
{
    if (lock == m_locked)
        return;
    if (lock)
        power_lock();
    else
        power_unlock();
    m_locked = lock;
}

void Configurator::rebuild()
{
    m_configView.clear();
    m_onlineView.clear();
    int pendingHeading = -1;
    for (size_t i = 0; i < m_rows.size(); ++i)
    {
        const Row& row = m_rows[i];
        if (!row.setting)
        {
            pendingHeading = int(i);
            continue;
        }
        const bool dev = row.group == pf::SettingGroup::Developer;
        if (dev && !m_show[int(Tab::Config)])
            continue;
        if (!AccountsBuilt && strcmp(row.setting->key, "cloud_saves") == 0)
            continue;
        if (!UpdaterBuilt && strcmp(row.setting->key, "startup_update_check") == 0)
            continue;
        std::vector<int>& view = row.group == pf::SettingGroup::Online ? m_onlineView : m_configView;
        if (pendingHeading >= 0)
            view.push_back(pendingHeading);
        pendingHeading = -1;
        view.push_back(int(i));
    }
    m_modRows.clear();
    std::vector<std::string> groups;
    for (const Mod& mod : m_mods)
    {
        if (std::find(groups.begin(), groups.end(), mod.view.group) == groups.end())
            groups.push_back(mod.view.group);
    }
    for (const std::string& group : groups)
    {
        bool headed = false;
        for (size_t i = 0; i < m_mods.size(); ++i)
        {
            const ModView& view = m_mods[i].view;
            if (view.group != group || (!view.supported && !m_show[int(Tab::Mods)]))
                continue;
            if (!headed)
                m_modRows.push_back(ModRow{ -1, group });
            headed = true;
            m_modRows.push_back(ModRow{ int(i), group });
        }
    }
}

void Configurator::setConfigFile(const std::string& path, pf::cfgfile::FileState state, const std::string& warning)
{
    m_configPath = path;
    m_configState = state;
    m_configWarning = state == pf::cfgfile::FileState::Unreadable ? warning : std::string();
}

const ModView* Configurator::fileView() const
{
    const int sel = selection();
    if (m_tab != Tab::Mods || m_modRows.empty())
        return nullptr;
    const int row = sel < rowCount() ? sel : rowCount() - 1;
    for (int i = row; i >= 0; --i)
    {
        if (!heading(i))
            return &m_mods[modAt(i)].view;
    }
    return m_mods.empty() ? nullptr : &m_mods[0].view;
}

std::string Configurator::fileLine() const
{
    if (m_tab == Tab::Update)
        return std::string();
    const ModView* view = fileView();
    const bool cfg = m_tab != Tab::Mods;
    const std::string& path = cfg ? m_configPath : view ? view->file : std::string();
    const pf::cfgfile::FileState state = cfg ? m_configState : view ? view->fileState : pf::cfgfile::FileState::Readable;
    if (path.empty())
        return std::string();
    if (state == pf::cfgfile::FileState::Missing)
        return path + " (not created yet)";
    if (state == pf::cfgfile::FileState::Unreadable)
        return path + " (unreadable)";
    return path;
}

std::string Configurator::fileWarning() const
{
    if (m_tab == Tab::Update)
        return std::string();
    if (m_tab != Tab::Mods)
        return m_configWarning;
    const ModView* view = fileView();
    return view ? view->warning : std::string();
}

float Configurator::defaultsHold() const
{
    if (!m_selectSince || m_selectDone)
        return 0.0f;
    return std::min(1.0f, float(m_nowUs - m_selectSince) / float(DefaultsHoldUs));
}

int Configurator::defaultsCount() const
{
    int count = 0;
    if (m_tab == Tab::Update)
        return 0;
    if (m_tab != Tab::Mods)
    {
        for (const Row& row : m_rows)
            count += row.setting && tabShows(row) && row.current != pf::defaultText(*row.setting);
    }
    else
    {
        for (const Mod& mod : m_mods)
            count += mod.view.supported && mod.current != resetOf(mod.view);
    }
    return count;
}

void Configurator::applyDefaults()
{
    if (m_tab == Tab::Update)
        return;
    if (m_tab != Tab::Mods)
    {
        for (Row& row : m_rows)
            if (row.setting && tabShows(row))
                setValue(row.current, pf::defaultText(*row.setting));
    }
    else
    {
        for (Mod& mod : m_mods)
            if (mod.view.supported)
                setValue(mod.current, resetOf(mod.view));
    }
}

int Configurator::firstSelectable(int from, int direction) const
{
    for (int i = from; i >= 0 && i <= rowCount(); i += direction)
    {
        if (selectable(i))
            return i;
    }
    return rowCount();
}

void Configurator::toggleShow()
{
    if (m_tab == Tab::Online || m_tab == Tab::Update)
        return;
#ifndef DEV_SETTINGS
    if (m_tab == Tab::Config)
        return;
#endif
    const int sel = selection();
    const bool buttons = onButtons();
    const int item = buttons ? -1 : m_tab == Tab::Config ? rowView()[sel] : modAt(sel);
    m_show[int(m_tab)] = !m_show[int(m_tab)];
    rebuild();
    int& index = m_selection[int(m_tab)];
    if (buttons)
    {
        index = rowCount();
        return;
    }
    for (int i = 0; i < rowCount(); ++i)
    {
        if ((m_tab == Tab::Config ? rowView()[i] : modAt(i)) == item)
        {
            index = i;
            return;
        }
    }
    const int from = std::min(sel, rowCount());
    index = firstSelectable(from, 1);
    if (index == rowCount() && from > 0)
    {
        const int back = firstSelectable(from - 1, -1);
        if (back < rowCount() && selectable(back))
            index = back;
    }
}

void Configurator::begin(uint64_t nowUs)
{
    m_startUs = m_nowUs = nowUs;
    m_screen = Screen::Manager;
    m_previous = 0;
    m_ignored = ~0u;
    if (m_continueActivation)
    {
        selectTab(Tab::Online);
        m_screen = Screen::Activating;
        m_actStep = ActivateStep::Save;
        m_actStarted = false;
        m_actMarked = m_marker != nullptr;
        m_actWaitUntil = nowUs + ActivateCheckWaitUs;
        lockPower(true);
    }
}

int Configurator::rowCount() const
{
    if (m_tab == Tab::Update)
        return updateState() == UpdateState::Available ? 1 : 0;
    if (m_tab == Tab::Online)
        return activateIndex() + (activationNeeded() ? 1 : 0);
    return m_tab == Tab::Mods ? int(m_modRows.size()) : int(rowView().size());
}

bool Configurator::heading(int index) const
{
    if (m_tab == Tab::Update || activateRow(index) || signInRow(index))
        return false;
    return m_tab != Tab::Mods ? configRow(index).setting == nullptr : m_modRows[index].mod < 0;
}

bool Configurator::selectable(int index) const
{
    if (index == rowCount())
        return true;
    if (heading(index))
        return false;
    return m_tab != Tab::Mods || m_mods[modAt(index)].view.supported;
}

#ifdef DEV_TOOLS
std::vector<std::pair<std::string, std::string>> Configurator::shownRows() const
{
    std::vector<std::pair<std::string, std::string>> out;
    if (m_tab == Tab::Mods)
        for (const ModRow& r : m_modRows)
            out.emplace_back(r.mod < 0 ? r.group : m_mods[r.mod].view.name, r.mod < 0 ? "" : m_mods[r.mod].current);
    else if (m_tab != Tab::Update)
        for (int i : rowView())
            out.emplace_back(m_rows[i].setting ? m_rows[i].setting->key : pf::settingGroupName(m_rows[i].group),
                             m_rows[i].setting ? m_rows[i].current : "");
    return out;
}
#endif

std::string Configurator::selectedKey() const
{
    const int index = selection();
    if (m_tab == Tab::Mods || m_tab == Tab::Update || index >= rowCount() || activateRow(index) ||
        signInRow(index) || !configRow(index).setting)
        return std::string();
    return configRow(index).setting->key;
}

void Configurator::selectKey(const char* key)
{
    const pf::Setting* setting = pf::findSetting(key);
    m_tab = setting && setting->group == pf::SettingGroup::Online ? Tab::Online : Tab::Config;
    for (int pass = 0; pass < 2; ++pass)
    {
        for (int i = 0; i < int(rowView().size()); ++i)
        {
            if (configRow(i).setting && strcmp(configRow(i).setting->key, key) == 0)
            {
                m_selection[int(m_tab)] = i;
                return;
            }
        }
        if (m_tab == Tab::Online)
            return;
        if (!m_show[int(Tab::Config)])
            toggleShow();
    }
}

std::string Configurator::value(const char* key) const
{
    for (const Row& row : m_rows)
    {
        if (row.setting && strcmp(row.setting->key, key) == 0)
            return row.current;
    }
    return std::string();
}

bool Configurator::changed(const char* key) const
{
    for (const Row& row : m_rows)
    {
        if (row.setting && strcmp(row.setting->key, key) == 0)
            return row.current != row.initial;
    }
    return false;
}

int Configurator::changeCount() const
{
    int count = 0;
    for (const Row& row : m_rows)
        count += row.current != row.initial;
    for (size_t i = 0; i < m_mods.size(); ++i)
        count += modChanged(int(i));
    return count;
}

std::vector<pf::cfgfile::Change> Configurator::configChanges() const
{
    std::vector<pf::cfgfile::Change> changes;
    for (const Row& row : m_rows)
    {
        if (row.setting && !(row.setting->flags & pf::SettingRegistry) && row.current != row.initial)
            changes.push_back({ row.setting->key, row.current, atDefault(*row.setting, row.current) });
    }
    return changes;
}

std::vector<pf::cfgfile::Change> Configurator::registryChanges() const
{
    std::vector<pf::cfgfile::Change> changes;
    for (const Row& row : m_rows)
    {
        if (row.setting && (row.setting->flags & pf::SettingRegistry) && row.current != row.initial)
            changes.push_back({ row.setting->key, row.current, atDefault(*row.setting, row.current) });
    }
    return changes;
}

std::string Configurator::savedRegistry() const
{
    std::string text = m_registryText;
    for (const pf::cfgfile::Change& change : registryChanges())
    {
        if (change.key != "language")
            continue;
        const std::string value = ug2::language::registryValueOf(change.value);
        text = pf::regfile::setString(text, RegistryPath, "Language",
                                      value.empty() ? std::string(ug2::language::DefaultRegistryName) : value);
    }
    return text;
}

std::string Configurator::savedConfig() const
{
    return pf::cfgfile::apply(m_cfgText, configChanges());
}

void Configurator::move(int delta)
{
    int& index = m_selection[int(m_tab)];
    int next = index;
    do
        next += delta;
    while (next >= 0 && next <= rowCount() && !selectable(next));
    if (next >= 0 && next <= rowCount())
        index = next;
}

void Configurator::changeValue(int direction, int steps)
{
    const int index = selection();
    if (index >= rowCount() || steps <= 0 || activateRow(index) || signInRow(index))
        return;
    if (m_tab == Tab::Mods)
    {
        Mod& mod = m_mods[modAt(index)];
        if (mod.view.kind != ModKind::Bool)
        {
            setValue(mod.current, steppedValue(mod.view, mod.current, direction, steps));
            return;
        }
        const bool on = mod.current == "0";
        setValue(mod.current, on ? "1" : "0");
        if (m_files)
            sendValues();
        const bool files = m_files && mod.view.id >= 0;
        if (on && files)
        {
            m_prerequisite = m_files->prerequisite(mod.view.id);
            if (m_prerequisite.needed)
            {
                m_afterComponent = modAt(index);
                m_askComponent = true;
                return;
            }
        }
        if (!on || (files ? m_files->requirementsMet(mod.view.id) : mod.view.requirements.empty()))
            return;
        if (files && mod.view.downloadSpace)
        {
            m_download = modAt(index);
            m_askDownload = true;
            return;
        }
        setValue(mod.current, "0");
        if (m_files)
            sendValues();
        return;
    }
    Row& row = configRow(index);
    const Setting& s = *row.setting;
    std::string value = row.current;
    switch (s.type)
    {
    case SettingType::Bool:
    {
        std::vector<std::string> options = { "off", "on" };
        if (s.flags & pf::SettingAuto)
            options.insert(options.begin(), "auto");
        const int count = int(options.size());
        int at = int(std::find(options.begin(), options.end(), value) - options.begin());
        if (at == count)
            at = direction > 0 ? -1 : count;
        value = options[((at + direction) % count + count) % count];
        break;
    }
    case SettingType::Enum:
    {
        const int count = pf::enumCount(s);
        int at = pf::enumIndex(s, value.c_str());
        if (at < 0)
            at = direction > 0 ? -1 : count;
        value = pf::enumName(s, ((at + direction) % count + count) % count);
        break;
    }
    case SettingType::Int:
    {
        const bool canGoBelow = (s.flags & (pf::SettingOff | pf::SettingAuto)) != 0;
        const char* below = (s.flags & pf::SettingOff) ? "off" : "auto";
        long long n;
        if (belowMin(s, value))
        {
            if (direction < 0)
                break;
            n = s.min - s.step;
        }
        else
        {
            int parsed = s.def;
            if (!pf::cfgfile::parseInt(value.c_str(), &parsed))
                parsed = s.def;
            n = parsed;
        }
        n += (long long)direction * steps * s.step;
        if (n < s.min)
        {
            value = canGoBelow ? below : std::to_string(s.min);
            break;
        }
        value = std::to_string(std::min<long long>(n, s.max));
        break;
    }
    case SettingType::String:
        break;
    }
    setValue(row.current, value);
}

void Configurator::resetValue()
{
    const int index = selection();
    if (index >= rowCount() || activateRow(index) || signInRow(index))
        return;
    if (m_tab == Tab::Mods)
    {
        Mod& mod = m_mods[modAt(index)];
        if (mod.view.supported)
            setValue(mod.current, resetOf(mod.view));
        return;
    }
    Row& row = configRow(index);
    if (row.setting->type != SettingType::String)
        setValue(row.current, pf::defaultText(*row.setting));
}

bool Configurator::repeat(uint32_t held, uint32_t button, uint64_t nowUs)
{
    const int i = int(std::find(Directions, Directions + 4, button) - Directions);
    if (!(held & button) || (m_ignored & button))
    {
        m_heldSince[i] = 0;
        return false;
    }
    if (!m_heldSince[i])
    {
        m_heldSince[i] = nowUs;
        m_nextRepeat[i] = nowUs + RepeatDelayUs;
        return true;
    }
    if (nowUs >= m_nextRepeat[i])
    {
        m_nextRepeat[i] += RepeatEveryUs;
        if (m_nextRepeat[i] < nowUs)
            m_nextRepeat[i] = nowUs + RepeatEveryUs;
        return true;
    }
    return false;
}

void Configurator::stick(const Input& input, uint64_t nowUs)
{
    const float dx = float(std::min(127, std::max(-127, input.stickX - 128)));
    const float dy = float(std::min(127, std::max(-127, input.stickY - 128)));
    const float magnitude = std::hypot(dx, dy) / 127.0f;
    if (magnitude <= StickDeadZone)
    {
        m_stickAxis = 0;
        m_stickSteps = 0.0;
        return;
    }
    const float angle = std::atan2(std::fabs(dy), std::fabs(dx)) * 57.29578f;
    const int dominant = std::fabs(dx) > std::fabs(dy) ? 1 : 2;
    if (std::fabs(angle - 45.0f) <= StickDiagonalBand || (m_stickAxis && dominant != m_stickAxis))
    {
        m_stickLastUs = nowUs;
        return;
    }
    if (!m_stickAxis)
    {
        m_stickAxis = dominant;
        m_stickSince = m_stickLastUs = nowUs;
        m_stickSteps = 1.0;
    }
    const double t = double(std::min(1.0f, (magnitude - StickDeadZone) / (1.0f - StickDeadZone)));
    const double held = double(nowUs - m_stickSince) / 1e6;
    const double base = m_stickAxis == 2 ? 4.0 + 16.0 * t : 3.0 + 27.0 * t;
    m_stickSteps += std::min(5000.0, base * (1.0 + 2.0 * held * held)) * double(nowUs - m_stickLastUs) / 1e6;
    m_stickLastUs = nowUs;
    const int steps = int(std::floor(m_stickSteps));
    if (steps <= 0)
        return;
    m_stickSteps -= steps;
    if (m_stickAxis == 2)
    {
        for (int i = 0; i < steps; ++i)
            move(dy < 0 ? -1 : 1);
        return;
    }
    const int index = selection();
    if (m_tab == Tab::Update)
        return;
    if (m_tab != Tab::Mods && index < rowCount() && !activateRow(index) && !signInRow(index) &&
        configRow(index).setting->type == SettingType::Int)
        changeValue(dx < 0 ? -1 : 1, steps);
    if (m_tab == Tab::Mods && index < rowCount() && (m_mods[modAt(index)].view.kind == ModKind::Int ||
                                                     m_mods[modAt(index)].view.kind == ModKind::Float))
        changeValue(dx < 0 ? -1 : 1, steps);
}

Outcome Configurator::update(const Input& given, uint64_t nowUs)
{
    m_nowUs = nowUs;
    pollOnline(nowUs);
    Input input = given;
    const bool quiet = nowUs < m_quietUntil;
    m_swallowTouch = given.touch && (m_swallowTouch || quiet);
    input.touch = given.touch && !m_swallowTouch;
    if (quiet)
        m_ignored |= given.buttons;
    const bool tilted = std::hypot(given.stickX - 128, given.stickY - 128) > 64 * StickDeadZone ||
                        std::abs(given.rightY - 128) >= 64;
    m_swallowStick = tilted && (m_swallowStick || quiet);
    if (m_swallowStick)
        input.stickX = input.stickY = input.rightY = 128;
    const uint32_t held = input.buttons;
    if (m_ignored == ~0u)
        m_ignored = held;
    m_ignored &= held;
    const uint32_t pressed = held & ~m_previous & ~m_ignored;
    m_previous = held;
    const bool released = m_touchDown && !input.touch;
    if (input.touch)
    {
        if (!m_touchDown)
        {
            m_touchStartX = input.touchX;
            m_touchStartY = input.touchY;
        }
        m_touchX = input.touchX;
        m_touchY = input.touchY;
    }
    m_touchDown = input.touch;
    auto tapped = [&](const Input&, Rect (*rect)(int)) {
        for (int i = 0; released && i < 2; ++i)
        {
            if (rect(i).contains(m_touchStartX, m_touchStartY) && rect(i).contains(m_touchX, m_touchY))
                return i;
        }
        return -1;
    };
    auto enter = [&](Screen screen) { go(screen, held); };
    auto runSave = [&](int job) {
        m_progress = ModFiles::Progress();
        m_stopping = false;
        m_complete = false;
        m_saving = true;
        if (m_files->startSave(job, &m_error))
            return enter(Screen::Downloading);
        m_saving = false;
        revertGroup();
        enter(Screen::DownloadError);
    };
    auto saveFlow = [&]() {
        const int job = m_files->saveJob();
        if (job >= 0)
        {
            for (size_t i = 0; i < m_mods.size(); ++i)
                if (m_mods[i].view.id == job)
                    m_download = int(i);
            m_forSave = !m_files->requirementsMet(job);
            if (m_forSave)
            {
                m_offer = m_files->offer(job);
                enter(Screen::ConfirmDownload);
            }
            else
                runSave(job);
            return Outcome::Running;
        }
        enter(Screen::Closed);
        return Outcome::SaveAndClose;
    };
    auto resume = [&]() {
        const int after = m_afterComponent;
        m_component = false;
        m_afterComponent = -1;
        m_resume = false;
        if (after == -2)
            return saveFlow();
        enter(Screen::Manager);
        if (after >= 0)
        {
            afterSwitch(after);
            if (m_askDownload)
            {
                m_askDownload = false;
                m_offer = m_files->offer(m_mods[m_download].view.id);
                enter(Screen::ConfirmDownload);
            }
        }
        return Outcome::Running;
    };
    auto beginSave = [&]() {
        sendValues();
        m_prerequisite = m_files->prerequisite(-1);
        if (m_prerequisite.needed)
        {
            m_component = true;
            m_afterComponent = -2;
            m_offer = m_prerequisite.offer;
            enter(Screen::ConfirmDownload);
            return Outcome::Running;
        }
        return saveFlow();
    };
    if (!m_packUpdate.empty() && m_screen == Screen::Manager)
    {
        if (m_packStarted || !m_files)
        {
            enter(Screen::Closed);
            return Outcome::Close;
        }
        m_packStarted = true;
        for (Mod& mod : m_mods)
            if (std::find(m_packUpdate.begin(), m_packUpdate.end(), mod.view.id) != m_packUpdate.end())
                setValue(mod.current, "1");
        return beginSave();
    }
    switch (m_screen)
    {
    case Screen::Manager:
        break;
    case Screen::ConfirmCancel:
    case Screen::ConfirmSave:
    {
        const int tap = tapped(input, choiceRect);
        if ((pressed & BtnCircle) || tap == 0)
            enter(Screen::Manager);
        else if ((pressed & BtnCross) || tap == 1)
        {
            const bool save = m_screen == Screen::ConfirmSave;
            if (save && m_files)
                return beginSave();
            enter(Screen::Closed);
            return save ? Outcome::SaveAndClose : Outcome::Close;
        }
        return Outcome::Running;
    }
    case Screen::Closed:
        return Outcome::Running;
    case Screen::ConfirmDownload:
    {
        const int tap = tapped(input, choiceRect);
        if (m_component && ((pressed & BtnCircle) || tap == 0))
            return resume();
        if (m_component && ((pressed & BtnCross) || tap == 1))
        {
            m_progress = ModFiles::Progress();
            m_progress.phase = m_offer.fromZip ? ModFiles::Phase::Check : ModFiles::Phase::Download;
            m_progress.file = m_offer.fromZip ? m_offer.zip : std::string();
            m_stopping = false;
            m_complete = false;
            if (m_files->startPrerequisite(&m_error))
                enter(Screen::Downloading);
            else
            {
                m_error = "Files for " + m_prerequisite.name + ": " + m_error + " The mod goes on without them.";
                m_resume = true;
                enter(Screen::DownloadError);
            }
            return Outcome::Running;
        }
        if ((pressed & BtnCircle) || tap == 0)
        {
            endDownload(false);
            enter(Screen::Manager);
        }
        else if ((pressed & BtnCross) || tap == 1)
        {
            m_progress = ModFiles::Progress();
            m_progress.phase = m_offer.fromZip ? ModFiles::Phase::Check : ModFiles::Phase::Download;
            m_progress.file = m_offer.fromZip ? m_offer.zip : std::string();
            m_stopping = false;
            m_complete = false;
            sendValues();
            if (m_files->start(m_mods[m_download].view.id, &m_error))
                enter(Screen::Downloading);
            else
            {
                endDownload(false);
                enter(Screen::DownloadError);
            }
        }
        return Outcome::Running;
    }
    case Screen::Downloading:
    case Screen::ConfirmStop:
    {
        if (m_complete)
        {
            if (pressed || released)
                enter(Screen::Manager);
            return Outcome::Running;
        }
        m_progress = m_files->progress();
        const ModFiles::Phase phase = m_progress.phase;
        if (m_component && (phase == ModFiles::Phase::Done || phase == ModFiles::Phase::Failed ||
                            phase == ModFiles::Phase::Cancelled))
        {
            finishFiles();
            if (phase != ModFiles::Phase::Failed)
                return resume();
            m_error = "Files for " + m_prerequisite.name + ": " + m_progress.error +
                      " The mod goes on without them; Save asks again.";
            m_resume = true;
            enter(Screen::DownloadError);
            return Outcome::Running;
        }
        if (m_saving && (phase == ModFiles::Phase::Done || phase == ModFiles::Phase::Failed ||
                         phase == ModFiles::Phase::Cancelled))
        {
            finishFiles();
            m_saving = false;
            if (phase == ModFiles::Phase::Done)
            {
                enter(Screen::Closed);
                return Outcome::SaveAndClose;
            }
            revertGroup();
            m_error = m_progress.error;
            enter(phase == ModFiles::Phase::Failed ? Screen::DownloadError : Screen::Manager);
            return Outcome::Running;
        }
        if (phase == ModFiles::Phase::Done && m_files->requirementsMet(m_mods[m_download].view.id))
        {
            finishFiles();
            endDownload(true);
            if (m_forSave)
            {
                m_forSave = false;
                if (!m_packUpdate.empty())      // another pack's files may be missing too
                {
                    sendValues();
                    return saveFlow();
                }
                runSave(m_mods[m_download].view.id);
                return Outcome::Running;
            }
            m_complete = true;
            m_progress.fraction = 1.0f;
            if (m_screen == Screen::ConfirmStop)
                enter(Screen::Downloading);
            return Outcome::Running;
        }
        if (phase == ModFiles::Phase::Done || phase == ModFiles::Phase::Failed || phase == ModFiles::Phase::Cancelled)
        {
            finishFiles();
            const bool met = phase == ModFiles::Phase::Done && m_files->requirementsMet(m_mods[m_download].view.id);
            if (phase == ModFiles::Phase::Done && !met)
                m_error = "The files are installed but the mod's requirements are still not met.";
            else if (phase == ModFiles::Phase::Failed)
                m_error = m_progress.error;
            endDownload(met);
            enter(phase == ModFiles::Phase::Cancelled || met ? Screen::Manager : Screen::DownloadError);
            return Outcome::Running;
        }
        const int tap = m_screen == Screen::ConfirmStop ? tapped(input, choiceRect) : -1;
        if (m_screen == Screen::Downloading)
        {
            if ((pressed & BtnCircle) && !m_stopping)
                enter(Screen::ConfirmStop);
        }
        else if ((pressed & BtnCircle) || tap == 0)
            enter(Screen::Downloading);
        else if ((pressed & BtnCross) || tap == 1)
        {
            m_files->cancel();
            m_stopping = true;
            enter(Screen::Downloading);
        }
        return Outcome::Running;
    }
    case Screen::DownloadError:
    case Screen::UpdateError:
    {
        if (((pressed & (BtnCross | BtnCircle)) || tapped(input, okRect) >= 0) && m_resume)
            return resume();
        if ((pressed & (BtnCross | BtnCircle)) || tapped(input, okRect) >= 0)
            enter(Screen::Manager);
        return Outcome::Running;
    }
    case Screen::ConfirmActivate:
    {
        const int tap = tapped(input, choiceRect);
        if ((pressed & BtnCircle) || tap == 0)
            enter(Screen::Manager);
        else if ((pressed & BtnCross) || tap == 1)
            startActivation(held);
        return Outcome::Running;
    }
    case Screen::ActivateError:
    {
        const int tap = tapped(input, choiceRect);
        if ((pressed & BtnCircle) || tap == 0)
        {
            m_continueActivation = false;
            enter(Screen::Manager);
        }
        else if ((pressed & BtnCross) || tap == 1)
            startActivation(held);
        return Outcome::Running;
    }
    case Screen::Activating:
        return activate(held, pressed);
    case Screen::Keyboard:
        keyboard(held, pressed, released);
        return Outcome::Running;
    case Screen::NameChecking:
        if (m_name.answers != m_nameAnswers)
        {
            const bool signIn = AccountsBuilt && m_name.answer == NameState::Taken && m_name.pass != PassState::Ready;
            if (!m_name.account && signIn && m_name.error.empty())
            {
                m_accountName = m_name.wanted;
                enter(Screen::AccountOffer);
            }
            else
                enter(Screen::NameResult);
        }
        return Outcome::Running;
    case Screen::AccountOffer:
    {
        const int tap = tapped(input, choiceRect);
        if ((pressed & BtnCircle) || tap == 0)
            enter(Screen::Manager);
        else if ((pressed & BtnCross) || tap == 1)
            startAccount(held);
        return Outcome::Running;
    }
    case Screen::AccountWorking:
        if (m_name.accountAnswers != m_accountAnswers)
            enter(Screen::AccountResult);
        return Outcome::Running;
    case Screen::AccountResult:
    {
        const bool choices = accountChoices();
        const int tap = choices ? tapped(input, choiceRect) : tapped(input, okRect) >= 0 ? 1 : -1;
        const bool wrongPhrase = m_name.step == AccountStep::WrongPassphrase;
        if (choices && ((pressed & BtnCross) || tap == 1))
            startAccount(held);
        else if (choices && wrongPhrase && ((pressed & BtnCircle) || tap == 0))
            openKeyboard(m_name.name, held);
        else if ((pressed & (BtnCross | BtnCircle)) || tap >= 0)
            enter(Screen::Manager);
        return Outcome::Running;
    }
    case Screen::NameResult:
    {
        const bool again = nameAgain();
        const int tap = again ? tapped(input, choiceRect) : tapped(input, okRect) >= 0 ? 0 : -1;
        if (again && ((pressed & BtnCross) || tap == 1))
            openKeyboard(m_name.wanted, held);
        else if ((pressed & (BtnCross | BtnCircle)) || tap == 0)
            enter(Screen::Manager);
        return Outcome::Running;
    }
    case Screen::Updating:
    {
        m_install = m_net->installStatus();
        switch (m_install.stage)
        {
        case UpdateStage::Ready:
            return Outcome::Update;
        case UpdateStage::Failed:
            m_error = "The update failed: " + m_install.error;
            enter(Screen::UpdateError);
            return Outcome::Running;
        case UpdateStage::Cancelled:
            enter(Screen::Manager);
            return Outcome::Running;
        default:
            break;
        }
        if ((pressed & BtnCircle) && m_install.stage != UpdateStage::Helper && !m_cancelUpdate)
        {
            m_cancelUpdate = true;
            m_net->cancelInstall();
        }
        return Outcome::Running;
    }
    }

    const int tap = tapped(input, buttonRect);
    if ((pressed & BtnCircle) || tap == 0)
    {
        enter(Screen::ConfirmCancel);
        return Outcome::Running;
    }
    if ((pressed & BtnStart) || tap == 1)
    {
        enter(Screen::ConfirmSave);
        return Outcome::Running;
    }
    if (m_tab == Tab::Update)
    {
        const Rect r = updaterButtonRect();
        const bool download = released && rowCount() && r.contains(m_touchStartX, m_touchStartY) && r.contains(m_touchX, m_touchY);
        return updateTab(input, pressed, download, nowUs);
    }
    if (m_tab == Tab::Online)
    {
        const int dy = input.rightY - 128;
        if (std::abs(dy) < 64)
            m_scrollAt = 0;
        else if (!m_scrollAt || nowUs >= m_scrollAt)
        {
            m_onlineScroll += dy > 0 ? 1 : -1;
            m_scrollAt = m_scrollAt ? m_scrollAt + ScrollEveryUs : nowUs + RepeatDelayUs;
        }
        m_onlineScroll = std::max(0, std::min(m_onlineScroll, planScrollMax()));
    }
    if (m_tab == Tab::Online && released && activationNeeded() &&
        activateButtonRect().contains(m_touchStartX, m_touchStartY) && activateButtonRect().contains(m_touchX, m_touchY))
    {
        enter(Screen::ConfirmActivate);
        return Outcome::Running;
    }
    if (pressed & BtnTriangle)
        toggleShow();
    if (!(held & BtnSelect) || (m_ignored & BtnSelect))
    {
        m_selectSince = 0;
        m_selectDone = false;
    }
    else if (!m_selectSince)
        m_selectSince = nowUs;
    else if (!m_selectDone && nowUs - m_selectSince >= DefaultsHoldUs)
    {
        applyDefaults();
        m_selectDone = true;
        m_flashUntil = nowUs + 1200000;
    }
    if (switchTab(pressed))
        return Outcome::Running;
    if (repeat(held, BtnUp, nowUs))
        move(-1);
    if (repeat(held, BtnDown, nowUs))
        move(1);
    const bool left = repeat(held, BtnLeft, nowUs), right = repeat(held, BtnRight, nowUs);
    if (onButtons())
    {
        if (left)
            m_buttonFocus = 0;
        if (right)
            m_buttonFocus = 1;
        if (pressed & BtnCross)
            enter(m_buttonFocus ? Screen::ConfirmSave : Screen::ConfirmCancel);
        else
            stick(input, nowUs);
        return Outcome::Running;
    }
    if (left)
        changeValue(-1, 1);
    if (right)
        changeValue(1, 1);
    if ((pressed & BtnCross) && activateRow(selection()))
    {
        enter(Screen::ConfirmActivate);
        return Outcome::Running;
    }
    if ((pressed & BtnCross) && usernameRow(selection()))
    {
        openKeyboard(m_name.name, held);
        return Outcome::Running;
    }
    if ((pressed & BtnCross) && passphraseRow(selection()))
    {
        m_signIn = false;
        openKeyboard(m_name.phrase, held, true);
        return Outcome::Running;
    }
    if (pressed & BtnCross)
    {
        const int index = selection();
        const bool stepped = m_tab == Tab::Mods ? m_mods[modAt(index)].view.kind == ModKind::Int ||
                                                    m_mods[modAt(index)].view.kind == ModKind::Float
                                                : configRow(index).setting->type == SettingType::Int;
        if (!stepped)
            changeValue(1, 1);
    }
    if (pressed & BtnSquare)
        resetValue();
    if (m_askComponent)
    {
        m_askComponent = false;
        m_component = true;
        m_offer = m_prerequisite.offer;
        enter(Screen::ConfirmDownload);
        return Outcome::Running;
    }
    if (m_askDownload)
    {
        m_askDownload = false;
        m_offer = m_files->offer(m_mods[m_download].view.id);
        enter(Screen::ConfirmDownload);
        return Outcome::Running;
    }
    stick(input, nowUs);
    return Outcome::Running;
}

void Configurator::go(Screen screen, uint32_t held)
{
    m_screen = screen;
    m_ignored = held;
    m_touchDown = false;
    for (uint64_t& since : m_heldSince)
        since = 0;
    lockPower(screen == Screen::Updating || screen == Screen::Activating);
}

bool Configurator::switchTab(uint32_t pressed)
{
    if (!(pressed & (BtnL | BtnR)))
        return false;
    const int next = std::min(TabCount - 1, std::max(0, int(m_tab) + ((pressed & BtnL) ? -1 : 1)));
    selectTab(Tab(next));
    m_selectDone = true;
    return true;
}

Outcome Configurator::updateTab(const Input& input, uint32_t pressed, bool tapped, uint64_t nowUs)
{
    const uint32_t held = input.buttons;
    if (switchTab(pressed))
        return Outcome::Running;
    if (repeat(held, BtnUp, nowUs))
        move(-1);
    if (repeat(held, BtnDown, nowUs))
        move(1);
    const bool left = repeat(held, BtnLeft, nowUs), right = repeat(held, BtnRight, nowUs);
    if (onButtons())
    {
        if (left)
            m_buttonFocus = 0;
        if (right)
            m_buttonFocus = 1;
        if (pressed & BtnCross)
            go(m_buttonFocus ? Screen::ConfirmSave : Screen::ConfirmCancel, held);
        else if (tapped)
            startUpdate(held);
        else
            stick(input, nowUs);
        return Outcome::Running;
    }
    if ((pressed & BtnCross) || tapped)
        startUpdate(held);
    else
        stick(input, nowUs);
    return Outcome::Running;
}

void Configurator::startUpdate(uint32_t held)
{
    if (updateState() != UpdateState::Available)
        return;
    std::string error;
    if (!saveEdits(&error))
    {
        m_error = "Not installed, the save failed: " + error;
        go(Screen::UpdateError, held);
        return;
    }
    m_cancelUpdate = false;
    m_install = OnlineNet::Install();
    m_net->install();
    go(Screen::Updating, held);
}

bool Configurator::saveEdits(std::string* error)
{
    if (!changeCount())
        return true;
    if (!m_saver)
    {
        *error = "nothing to save with";
        return false;
    }
    if (!m_saver->save(*this, error))
        return false;
    markSaved();
    return true;
}

void Configurator::markSaved()
{
    m_packsChecked = m_onlineKnown = false;
    if (!configChanges().empty() || m_configState == pf::cfgfile::FileState::Unreadable)
    {
        m_configState = pf::cfgfile::FileState::Readable;
        m_configWarning.clear();
    }
    m_cfgText = savedConfig();
    m_registryText = savedRegistry();
    for (Row& row : m_rows)
        row.initial = row.current;
    std::vector<std::string> written;
    for (size_t i = 0; i < m_mods.size(); ++i)
        if (modChanged(int(i)) || m_mods[i].view.fileState == pf::cfgfile::FileState::Unreadable)
            written.push_back(m_mods[i].view.file);
    for (Mod& mod : m_mods)
    {
        mod.initial = mod.current;
        if (std::find(written.begin(), written.end(), mod.view.file) == written.end())
            continue;
        mod.view.fileState = pf::cfgfile::FileState::Readable;
        mod.view.warning.clear();
    }
}

void Configurator::sendValues()
{
    std::vector<std::pair<int, std::string>> values;
    for (const Mod& mod : m_mods)
        if (mod.view.id >= 0)
            values.push_back({ mod.view.id, mod.current });
    m_files->values(values);
}

void Configurator::revertGroup()
{
    for (Mod& mod : m_mods)
        if (mod.view.id >= 0 && mod.view.downloadName == m_mods[m_download].view.downloadName)
            setValue(mod.current, mod.initial);
}

// Mods tab values back to the saved ones: an activation that stopped (it saved the player's edits first).
void Configurator::finishFiles()
{
    m_files->finish();
    m_packsChecked = m_onlineKnown = false;     // the work may have changed the car packs' install
}

void Configurator::dropUnsaved()
{
    for (Mod& mod : m_mods)
        setValue(mod.current, mod.initial);
    sendValues();
}

void Configurator::afterSwitch(int modIndex)
{
    Mod& mod = m_mods[modIndex];
    if (mod.current == "0" || m_files->requirementsMet(mod.view.id))
        return;
    if (mod.view.downloadSpace)
    {
        m_download = modIndex;
        m_askDownload = true;
        return;
    }
    setValue(mod.current, "0");
    sendValues();
}

void Configurator::endDownload(bool installed)
{
    if (!m_forSave)
        setValue(m_mods[m_download].current, installed ? "1" : "0");
    else if (!installed)
    {
        revertGroup();
        m_forSave = false;
    }
    if (!installed)
        return;
    for (Mod& mod : m_mods)
    {
        if (mod.view.downloadName != m_mods[m_download].view.downloadName || mod.view.id < 0)
            continue;
        if (m_files->requirementsMet(mod.view.id))
            mod.view.requirements.clear(), m_onlineKnown = false;
        const std::string saved = m_files->savedValue(mod.view.id);
        if (saved.empty())
            continue;
        if (mod.current == mod.initial)
            setValue(mod.current, saved);
        mod.initial = saved;
    }
}

namespace
{

std::string megabytes(uint64_t bytes, bool roundUp)
{
    const uint64_t mb = 1000000;
    if (roundUp)
        return std::to_string((bytes + mb - 1) / mb) + " MB";
    char text[32];
    snprintf(text, sizeof(text), "%.1f MB", double(bytes) / double(mb));
    return text;
}

}

std::string Configurator::componentText() const
{
    const std::string space = "Total free space required: " + megabytes(m_offer.space, true) + ". ";
    const std::string intro = "This mod uses " + m_prerequisite.name;
    if (m_offer.fromZip)
        return intro + ", found in " + m_offer.zip + " in " + m_offer.folder + "\n" + space + "Install from it?";
    return (m_offer.problem.empty() ? std::string() : m_offer.problem + "\n") + intro + ", downloaded first from " +
           (m_prerequisite.from.empty() ? "the internet" : m_prerequisite.from) + ". " + space +
           "Begin download? Go Back: the mod goes on without it." +
           (m_offer.problem.empty() && !m_offer.zip.empty()
                ? "\nOr copy " + m_offer.zip + " to " + m_offer.folder + "."
                : std::string());
}

std::string Configurator::popupText() const
{
    switch (m_screen)
    {
    case Screen::ConfirmDownload:
    {
        if (m_component)
            return componentText();
        const ModView& view = m_mods[m_download].view;
        const std::string space = "Total free space required: " +
                                  megabytes(m_offer.space ? m_offer.space : view.downloadSpace, true) + ". ";
        if (m_offer.fromZip)
            return "This mod requires files for " + view.downloadName + ".\n" + m_offer.zip + " was found in " +
                   m_offer.folder + "\n" + space + "Install from it?";
        return (m_offer.problem.empty() ? std::string() : m_offer.problem + "\n") + "This mod requires files for " +
               view.downloadName + " to be downloaded from " +
               (view.downloadFrom.empty() ? "the internet" : view.downloadFrom) + ". " + space + "Begin download?" +
               (m_offer.problem.empty() && !m_offer.zip.empty()
                    ? "\nOr copy " + m_offer.zip + " to " + m_offer.folder + " and switch it on again."
                    : std::string());
    }
    case Screen::ConfirmStop:
        return m_saving ? "Stop the install? The mod stays as it was and its switches go back."
               : m_offer.fromZip ? std::string("Stop the install? The files unpacked so far will be removed. The ") +
                                       (m_offer.zip.size() > 4 && !strcasecmp(m_offer.zip.c_str() + m_offer.zip.size() - 4,
                                                                               ".zip") ? "zip" : "archive") + " stays."
                        : "Stop the download? The files fetched so far will be removed.";
    case Screen::DownloadError:
    case Screen::UpdateError:
    case Screen::ActivateError:
        return m_error;
    default:
        return std::string();
    }
}

std::string Configurator::progressText() const
{
    if (m_complete)
        return m_progress.step.empty() ? "Install complete" : m_progress.step;
    if (m_stopping)
        return "Cancelling...";
    switch (m_progress.phase)
    {
    case ModFiles::Phase::Check:
        return "Checking " + m_progress.file + ": " + megabytes(m_progress.downloaded, false) + " / " +
               megabytes(m_progress.total, false);
    case ModFiles::Phase::Download:
        return (m_progress.file.empty() ? std::string() : m_progress.file + ": ") +
               megabytes(m_progress.downloaded, false) + " / " + megabytes(m_progress.total, false);
    case ModFiles::Phase::Unpack:
        return m_progress.file.empty() ? "Unpacking..." : "Unpacking " + m_progress.file + "...";
    default:
        return m_progress.step.empty() ? "Installing..." : m_progress.step;
    }
}

std::vector<std::string> onlineUnmet(const std::vector<ModView>& views, const std::vector<std::string>& values,
                                     const online::Published& published, const char* version,
                                     const std::vector<std::string>& extra)
{
    const online::Rules& rules = online::compiled();
    std::vector<online::Value> found(rules.rules.size());
    for (size_t i = 0; i < views.size() && i < values.size(); ++i)
    {
        const ModView& view = views[i];
        if (view.onlineRule < 0 || size_t(view.onlineRule) >= found.size())
            continue;
        online::Value& v = found[size_t(view.onlineRule)];
        v.known = true;
        v.present = view.kind == ModKind::Bool || !values[i].empty();
        // Shown off for missing files but on in the ini: on, as game.bin's check reads it.
        const bool iniOn = !view.requirements.empty() && view.value == "1";
        v.number = view.kind == ModKind::Bool ? (values[i] != "0" || iniOn ? 1 : 0) : atof(values[i].c_str());
        v.absent = view.onlineAbsent;
        v.filesMet = view.requirements.empty();
    }
    std::vector<std::string> out = online::unmet(rules, published, version, found);
    for (const std::string& line : extra)
        if (std::find(out.begin(), out.end(), line) == out.end())
            out.push_back(line);
    return out;
}

void Configurator::setOnline(const online::Published& published, OnlineNet* net)
{
    m_published = published;
    m_onlineKnown = false;
    m_net = net;
}

void Configurator::selectTab(Tab tab)
{
    if (int(tab) >= TabCount)
        tab = Tab::Mods;
    if ((tab == Tab::Online || tab == Tab::Update) && m_tab != tab)
        m_tabOpened = true;
    const bool opened = m_tab != tab;
    m_tab = tab;
    if (opened && tab == Tab::Online && activationNeeded())
        m_selection[int(tab)] = activateIndex();
}

namespace
{

const char ConnectLine[] = "Check your internet connection and try again.";

// The value a rule needs; empty when met or free.
std::string requiredValue(const online::Rule& rule, const ModView& view, const std::string& current)
{
    const bool present = view.kind == ModKind::Bool || !current.empty();
    const double number = view.kind == ModKind::Bool ? (current != "0" ? 1 : 0) : atof(current.c_str());
    const bool on = present && number != 0;
    switch (rule.need)
    {
    case online::Need::Any:
        return std::string();
    case online::Need::On:
        return on ? std::string() : "1";
    case online::Need::Off:
        return on ? "0" : std::string();
    case online::Need::Equal:
        return (present ? number : view.onlineAbsent) == rule.value ? std::string() : formatModValue(rule.value);
    }
    return std::string();
}

const online::Rule* ruleOf(const ModView& view)
{
    const online::Rules& rules = online::compiled();
    return view.onlineRule >= 0 && size_t(view.onlineRule) < rules.rules.size() ? &rules.rules[size_t(view.onlineRule)]
                                                                              : nullptr;
}

bool needsFiles(const ModView& view)
{
    const online::Rule* rule = ruleOf(view);
    return rule && rule->need == online::Need::On && !view.requirements.empty();
}

}

ActivationPlan Configurator::makePlan() const
{
    ActivationPlan plan;
    plan.update = updateRequired();
    if (plan.update && m_netStatus.available)
        plan.updateTo = m_netStatus.latest;
    if (plan.update)
        return plan;
    std::vector<std::string> named;
    for (const Mod& mod : m_mods)
    {
        const ModView& view = mod.view;
        const online::Rule* rule = ruleOf(view);
        if (!rule)
            continue;
        const std::string need = requiredValue(*rule, view, mod.current);
        if (!need.empty())
            plan.modValues.push_back(view.name + ": " + shownModValue(view, mod.current) + " -> " + shownModValue(view, need));
        const std::string files = view.downloadName.empty() ? view.name : view.downloadName;
        if (needsFiles(view) && std::find(named.begin(), named.end(), files) == named.end())
        {
            named.push_back(files);
            plan.downloads.push_back(files + " files" + (view.downloadSpace ? ", " + megabytes(view.downloadSpace, true) : ""));
        }
    }
    if (value("online_features") == "off")
        plan.configValues.push_back("online_features: off -> on");
    if (m_usernames && !m_name.problem.empty())
        plan.username.push_back((m_name.name.empty() ? std::string("none") : m_name.name) + " -> a new automatic one");
    return plan;
}

std::vector<PlanLine> Configurator::makePlanLines(const ActivationPlan& plan) const
{
    std::vector<PlanLine> lines;
    if (plan.update)
    {
        lines.push_back({ "Update the game to " + (plan.updateTo.empty() ? std::string("the latest version")
                                                                         : "v" + plan.updateTo), true });
        lines.push_back({ AfterUpdateLine, false });
        if (!m_netStatus.checkError.empty())
            lines.push_back({ "Update check failed: " + m_netStatus.checkError, false });
    }
    auto group = [&](const char* heading, const std::vector<std::string>& items) {
        if (items.empty())
            return;
        lines.push_back({ heading, true });
        for (const std::string& item : items)
            lines.push_back({ item, false });
    };
    group("Change mod values", plan.modValues);
    group("Download mods", plan.downloads);
    group("Update configuration values", plan.configValues);
    group("Change username", plan.username);
    return lines;
}

bool Configurator::activateRow(int index) const
{
    return m_tab == Tab::Online && index == activateIndex() && activationNeeded();
}

bool Configurator::usernameRow(int index) const
{
    return m_usernames && m_tab == Tab::Online && index == int(rowView().size());
}

bool Configurator::passphraseRow(int index) const
{
    return AccountsBuilt && m_usernames && m_tab == Tab::Online && index == int(rowView().size()) + 1;
}

void Configurator::setUsernames(Usernames* names)
{
    m_usernames = names;
    m_name = names ? names->view() : Usernames::View();
    m_onlineKnown = false;
    m_savedName = m_name.cfgName;
    m_savedPhrase = m_name.phrase;
}

// m_cfgText follows a key saved apart, so Save keeps it.
void Configurator::keepApart(const char* key, const std::string& value)
{
    m_cfgText = pf::cfgfile::apply(m_cfgText, { { key, value, value.empty() } });
}

void Configurator::refreshName()
{
    if (!m_usernames)
        return;
    Usernames::View now = m_usernames->view();
    if (now.name != m_name.name || now.problem != m_name.problem || now.state != m_name.state || now.account != m_name.account)
        m_onlineKnown = false;
    m_name = std::move(now);
    if (m_name.cfgName != m_savedName)
    {
        keepApart("revived_name", m_name.cfgName);
        m_savedName = m_name.cfgName;
    }
    if (m_name.phrase != m_savedPhrase)
    {
        keepApart("revived_passphrase", m_name.phrase);
        m_savedPhrase = m_name.phrase;
    }
}

void Configurator::openKeyboard(const std::string& text, uint32_t held, bool passphrase)
{
    m_forPassphrase = passphrase;
    m_keyTried = false;
    keyboardTyped(text, int(text.size()));
    std::string error = "this build has none";
    if (m_keyboard && m_keyboard->open(text, unsigned(keyboardMax()), &error))
    {
        go(Screen::Keyboard, held);
        return;
    }
    m_forPassphrase = false;
    m_error = "The keyboard could not be opened (" + error + ").";
    go(Screen::UpdateError, held);
}

size_t Configurator::keyboardMax() const
{
    if (m_forPassphrase)
        return roam::xyz::PhraseMax;
    return m_name.pass == PassState::Ready ? roam::username::ClaimedMaxChars : roam::username::MaxChars;
}

std::string Configurator::keyboardText() const
{
    return m_keys;
}

std::string Configurator::keyboardProblem() const
{
    if (m_forPassphrase)
    {
        const size_t words = roam::xyz::phraseWords(m_keys).size();
        if (m_signIn && m_keys.empty())
            return "Enter the passphrase of " + m_accountName;
        if (m_keys.empty() || words == size_t(roam::xyz::PhraseWords))
            return std::string();
        return "A passphrase has " + std::to_string(roam::xyz::PhraseWords) + " words after " + roam::xyz::PhrasePrefix +
               "; this has " + std::to_string(words);
    }
    using roam::username::Rule;
    const bool claimed = m_name.pass == PassState::Ready;
    switch (roam::username::check(m_keys, claimed))
    {
    case Rule::Ok:
        return std::string();
    case Rule::Short:
        return "At least " + std::to_string(roam::username::MinChars) + " characters";
    case Rule::Long:
        return "At most " + std::to_string(claimed ? roam::username::ClaimedMaxChars : roam::username::MaxChars) +
               " characters";
    case Rule::Character:
        return "Letters, digits, - and _ only";
    case Rule::Blocked:
        break;
    }
    return "This username is not allowed";
}

std::string Configurator::keyboardNote() const
{
    const std::string problem = m_keyTried ? keyboardProblem() : std::string();
    if (!problem.empty())
        return problem;
    if (m_forPassphrase)
        return m_dropped ? "Only letters, digits, - and spaces are kept"
               : m_signIn ? "The passphrase of " + m_accountName + ": nfsu2-xyz and 8 words"
                          : "nfsu2-xyz and the 8 words of your nfsu2.xyz passphrase; empty removes it";
    return m_dropped ? "Only letters, digits, - and _ are kept" : "Letters, digits, - and _";
}

void Configurator::keyboardTyped(const std::string& text, int caret)
{
    std::string before = m_keys;
    wipeKeys();
    m_caret = 0;
    m_dropped = false;
    const size_t most = keyboardMax();
    for (size_t i = 0; i < text.size(); ++i)
    {
        const char c = text[i];
        const bool kept = m_forPassphrase ? (roam::username::character(c) && c != '_') || c == ' ' : roam::username::character(c);
        if (!kept)
        {
            m_dropped = true;
            continue;
        }
        if (m_keys.size() >= most)
            break;
        m_keys += c;
        m_caret += int(i) < caret;
    }
    if (m_keys != before)
        m_keyTried = false;
    std::fill(before.begin(), before.end(), '\0');
}

void Configurator::wipeKeys()
{
    std::fill(m_keys.begin(), m_keys.end(), '\0');
    m_keys.clear();
}

void Configurator::closeKeyboard(Screen next, uint32_t held)
{
    m_keyboard->close();
    if (m_forPassphrase)
        wipeKeys();
    m_forPassphrase = false;
    m_signIn = false;
    m_quietUntil = m_nowUs + KeyboardQuietUs;
    m_swallowTouch = m_swallowStick = true;
    go(next, held);
}

void Configurator::keyboardDone(uint32_t held)
{
    m_keyTried = true;
    if (!keyboardProblem().empty())
        return;
    if (m_forPassphrase && m_signIn)
    {
        m_accountAnswers = m_name.accountAnswers;
        m_usernames->signIn(m_accountName, m_keys);
        closeKeyboard(Screen::AccountWorking, held);
        return;
    }
    if (m_forPassphrase)
    {
        std::string phrase = roam::xyz::phrase(m_keys);
        m_usernames->setPassphrase(m_keys);
        keepApart("revived_passphrase", phrase);
        std::fill(phrase.begin(), phrase.end(), '\0');
        closeKeyboard(Screen::Manager, held);
        refreshName();
        return;
    }
    m_nameAnswers = m_name.answers;
    if (m_keys == m_name.name)
        m_usernames->verify();
    else
        m_usernames->choose(m_keys);
    closeKeyboard(Screen::NameChecking, held);
}

void Configurator::keyboard(uint32_t held, uint32_t pressed, bool released)
{
    std::string text;
    int caret = 0;
    const Keyboard::Event event = m_keyboard->poll(&text, &caret);
    if (event == Keyboard::Event::Text || event == Keyboard::Event::Enter)
        keyboardTyped(text, caret);
    std::fill(text.begin(), text.end(), '\0');
    const auto tapped = [&](int which) {
        const Rect r = keyboardButtonRect(which);
        return released && r.contains(m_touchStartX, m_touchStartY) && r.contains(m_touchX, m_touchY);
    };
    if (event == Keyboard::Event::Closed || (pressed & BtnCircle) || tapped(0))
        closeKeyboard(Screen::Manager, held);
    else if (event == Keyboard::Event::Enter || (pressed & BtnStart) || tapped(1))
        keyboardDone(held);
}

std::string Configurator::nameStateText() const
{
    switch (m_name.state)
    {
    case NameState::Checking:
        return "checking...";
    case NameState::Yours:
        return "claimed by your passphrase";
    case NameState::Free:
        return AccountsBuilt ? "not claimed" : "free";
    case NameState::Taken:
        return "claimed by another player";
    case NameState::NotAllowed:
        return "not allowed";
    case NameState::Limited:
        return "try again later";
    case NameState::NoConnection:
        return "no connection";
    case NameState::Unknown:
        break;
    }
    return m_name.automatic ? "automatic" : "";
}

// Create or Try Again beside Go Back or Other Name.
bool Configurator::accountChoices() const
{
    return m_name.step == AccountStep::WrongPassphrase;
}

void Configurator::startAccount(uint32_t held)
{
    openKeyboard(std::string(), held, true);
    m_signIn = m_screen == Screen::Keyboard;
}

std::string Configurator::phraseFileLine() const
{
    return "kept in plain text in " + (m_configPath.empty() ? std::string("the settings file") : m_configPath) +
           " as revived_passphrase";
}

std::string Configurator::accountText() const
{
    const std::string& name = m_accountName;
    if (m_screen == Screen::AccountOffer)
    {
        return name + " is already claimed at nfsu2.xyz. If it is your account, enter its passphrase.";
    }
    if (m_screen == Screen::AccountWorking)
        return m_signIn || m_name.step == AccountStep::Verifying ? "Checking the passphrase at nfsu2.xyz..."
                                                                  : "Setting up the account at nfsu2.xyz...";
    switch (m_name.step)
    {
    case AccountStep::Created:
        return "Your nfsu2.xyz account " + name + " is ready. Its passphrase is in the Online tab, and " +
               phraseFileLine() + ".";
    case AccountStep::NeedsBrowser:
        return "The passphrase is made and " + phraseFileLine() + ", but nfsu2.xyz wants a browser check to claim " +
               name + ": open nfsu2.xyz in a browser, enter the passphrase and claim " + name + " there.";
    case AccountStep::Verified:
        return "Signed in: " + name + " is your nfsu2.xyz account. The passphrase is " + phraseFileLine() + ".";
    case AccountStep::WrongPassphrase:
        return "This passphrase does not own " + name + ". Try again, or pick another name.";
    case AccountStep::NotClaimed:
        return name + " is not claimed at nfsu2.xyz. Create your account at nfsu2.xyz in a browser, then enter its "
               "passphrase here.";
    case AccountStep::Taken:
        return name + " was just claimed by another player. Pick another name.";
    case AccountStep::Limited:
        return "nfsu2.xyz asks to wait: try again later.";
    case AccountStep::NoConnection:
        return "No answer from nfsu2.xyz: try again later.";
    default:
        break;
    }
    return "The account could not be set up" + (m_name.error.empty() ? std::string(".") : ": " + m_name.error + ".");
}

// The name result offers Edit.
bool Configurator::nameAgain() const
{
    if (m_name.answer == NameState::Free)
        return m_name.name != m_name.wanted;
    return (m_name.answer == NameState::Taken || m_name.answer == NameState::NotAllowed) && m_name.notice.empty();
}

std::string Configurator::passStateText() const
{
    switch (m_name.pass)
    {
    case PassState::Invalid:
        return "not a passphrase";
    case PassState::Making:
        return "making its key...";
    case PassState::Ready:
        return "set";
    case PassState::Failed:
        return "its key could not be made";
    case PassState::Unavailable:
        return "this build cannot make its key";
    case PassState::None:
        break;
    }
    return std::string();
}

int Configurator::nextDownload() const
{
    for (size_t i = 0; i < m_mods.size(); ++i)
        if (needsFiles(m_mods[i].view))
            return int(i);
    return -1;
}

void Configurator::startActivation(uint32_t held)
{
    m_actStep = ActivateStep::Save;
    m_actStarted = false;
    m_actWaitUntil = m_nowUs + ActivateCheckWaitUs;
    m_error.clear();
    m_errorDetail.clear();
    go(Screen::Activating, held);
}

void Configurator::stopActivation(const std::string& error, const std::string& detail, uint32_t held)
{
    std::string ignored;
    if (m_actMarked && m_marker)
        m_marker->set(false, &ignored);
    m_actMarked = false;
    m_actStarted = false;
    m_error = error;
    m_errorDetail = detail;
    go(Screen::ActivateError, held);
}

void Configurator::endActivation(uint32_t held)
{
    std::string ignored;
    if (m_actMarked && m_marker)
        m_marker->set(false, &ignored);
    m_actMarked = false;
    m_actStarted = false;
    m_actStep = ActivateStep::Done;
    m_continueActivation = false;
    go(Screen::Manager, held);
}

Outcome Configurator::activate(uint32_t held, uint32_t pressed)
{
    std::string error;
    switch (m_actStep)
    {
    case ActivateStep::Save:
        if (!saveEdits(&error))
        {
            stopActivation("Your changes could not be saved.", error, held);
            return Outcome::Running;
        }
        m_actStep = updateRequired() ? ActivateStep::Update : ActivateStep::Download;
        return Outcome::Running;
    case ActivateStep::Update:
        if (!m_actStarted)
        {
            const UpdateState state = updateState();
            if (m_continueActivation)
                stopActivation("The game is still too old for online play.",
                               !m_noticeGood && !m_notice.empty() ? m_notice : onlineUnmet()[0], held);
            else if (state == UpdateState::Checking && m_nowUs < m_actWaitUntil)
                return Outcome::Running;
            else if (state == UpdateState::Unavailable)
                stopActivation("This build has no updater.", std::string(), held);
            else if (state == UpdateState::Checking || state == UpdateState::CheckFailed)
                stopActivation(std::string("Could not connect to the update server. ") + ConnectLine, m_netStatus.checkError,
                               held);
            else if (state == UpdateState::Latest)
                stopActivation("No newer version is published yet.", std::string(), held);
            else if (m_marker && !m_marker->set(true, &error))
                stopActivation("The activation could not be kept for after the update.", error, held);
            else
            {
                m_actMarked = m_marker != nullptr;
                m_install = OnlineNet::Install();
                m_cancelUpdate = false;
                m_actFetching = true;
                m_net->install();
                m_actStarted = true;
            }
            return Outcome::Running;
        }
        m_install = m_net->installStatus();
        switch (m_install.stage)
        {
        case UpdateStage::Ready:
            return Outcome::Update;
        case UpdateStage::Failed:
            stopActivation(m_actFetching && m_install.error.find("space") == std::string::npos
                               ? std::string("Could not download the update. ") + ConnectLine
                               : std::string("The update could not be installed."),
                           m_install.error, held);
            return Outcome::Running;
        case UpdateStage::Cancelled:
            endActivation(held);
            return Outcome::Running;
        default:
            break;
        }
        m_actFetching = m_install.stage == UpdateStage::Download;
        if ((pressed & BtnCircle) && m_install.stage != UpdateStage::Helper && !m_cancelUpdate)
        {
            m_cancelUpdate = true;
            m_net->cancelInstall();
        }
        return Outcome::Running;
    case ActivateStep::Download:
    {
        if (!m_actStarted)
        {
            const int mod = nextDownload();
            if (mod < 0)
            {
                m_actStep = ActivateStep::Values;
                return Outcome::Running;
            }
            const ModView& view = m_mods[mod].view;
            const std::string files = (view.downloadName.empty() ? view.name : view.downloadName) + " files";
            if (!m_files || !view.downloadSpace || view.id < 0)
            {
                stopActivation("The " + files + " cannot be downloaded here.", view.requirements, held);
                return Outcome::Running;
            }
            m_download = mod;
            m_progress = ModFiles::Progress();
            m_stopping = false;
            m_complete = false;
            // A car pack's download starts only with cars chosen: its rows take the values online play needs first.
            for (Mod& row : m_mods)
                if (row.view.downloadName == view.downloadName && ruleOf(row.view))
                {
                    const std::string need = requiredValue(*ruleOf(row.view), row.view, row.current);
                    if (!need.empty())
                        setValue(row.current, need);
                }
            sendValues();
            if (!m_files->start(view.id, &error))
            {
                dropUnsaved();
                stopActivation("Could not download the " + files + ".", error, held);
                return Outcome::Running;
            }
            m_actStarted = true;
            m_actFetching = true;
            return Outcome::Running;
        }
        const ModView& view = m_mods[m_download].view;
        const std::string files = (view.downloadName.empty() ? view.name : view.downloadName) + " files";
        m_progress = m_files->progress();
        const ModFiles::Phase phase = m_progress.phase;
        if (phase == ModFiles::Phase::Done || phase == ModFiles::Phase::Failed || phase == ModFiles::Phase::Cancelled)
        {
            finishFiles();
            m_actStarted = false;
            const bool met = phase == ModFiles::Phase::Done && m_files->requirementsMet(view.id);
            if (!met)
                dropUnsaved();
            if (phase == ModFiles::Phase::Cancelled)
                endActivation(held);
            else if (phase == ModFiles::Phase::Failed)
                stopActivation(m_actFetching ? "Could not download the " + files + ". " + ConnectLine
                                             : "The " + files + " could not be installed.", m_progress.error, held);
            else if (!met)
                stopActivation("The " + files + " are installed but still not found.", view.requirements, held);
            else
                endDownload(true);
            return Outcome::Running;
        }
        m_actFetching = phase == ModFiles::Phase::Download;
        if ((pressed & BtnCircle) && !m_stopping)
        {
            m_files->cancel();
            m_stopping = true;
        }
        return Outcome::Running;
    }
    case ActivateStep::Values:
        for (Mod& mod : m_mods)
        {
            const online::Rule* rule = ruleOf(mod.view);
            const std::string need = rule ? requiredValue(*rule, mod.view, mod.current) : std::string();
            if (!need.empty())
                setValue(mod.current, need);
        }
        for (Row& row : m_rows)
            if (row.setting && strcmp(row.setting->key, "online_features") == 0)
                setValue(row.current, "on");
        if (m_usernames && !m_name.problem.empty())
        {
            if (!m_usernames->makeNew(&error))
            {
                stopActivation("No username could be made.", error, held);
                return Outcome::Running;
            }
            refreshName();
        }
        m_actStep = ActivateStep::Install;
        m_actStarted = false;
        m_actComponent = false;
        m_actJob = -1;
        return Outcome::Running;
    case ActivateStep::Install:
        if (m_files && !m_actStarted)
        {
            sendValues();
            if (!m_actComponent)
            {
                m_actComponent = true;
                m_prerequisite = m_files->prerequisite(-1);
                if (m_prerequisite.needed)
                {
                    if (!m_files->startPrerequisite(&error))
                    {
                        stopActivation("Could not download the " + m_prerequisite.name + " files.", error, held);
                        return Outcome::Running;
                    }
                    m_progress = ModFiles::Progress();
                    m_stopping = false;
                    m_actStarted = true;
                    m_actFetching = true;
                    return Outcome::Running;
                }
            }
            const int job = m_files->saveJob();
            if (job >= 0 && job == m_actJob)
            {
                stopActivation("The mods are installed but still not found.", std::string(), held);
                return Outcome::Running;
            }
            if (job >= 0)
            {
                m_actJob = job;
                m_stopping = false;
                for (size_t i = 0; i < m_mods.size(); ++i)
                    if (m_mods[i].view.id == job)
                        m_download = int(i);
                m_progress = ModFiles::Progress();
                if (!m_files->startSave(job, &error))
                {
                    stopActivation("The mods could not be installed.", error, held);
                    return Outcome::Running;
                }
                m_actStarted = true;
                m_actFetching = false;
                return Outcome::Running;
            }
        }
        if (m_actStarted)
        {
            m_progress = m_files->progress();
            const ModFiles::Phase phase = m_progress.phase;
            if (phase == ModFiles::Phase::Done || phase == ModFiles::Phase::Failed || phase == ModFiles::Phase::Cancelled)
            {
                finishFiles();
                m_actStarted = false;
                if (phase == ModFiles::Phase::Cancelled)
                    endActivation(held);
                else if (phase == ModFiles::Phase::Failed)
                    stopActivation(m_actFetching ? std::string("Could not download the mod files. ") + ConnectLine
                                                 : std::string("The mods could not be installed."), m_progress.error, held);
                return Outcome::Running;
            }
            m_actFetching = phase == ModFiles::Phase::Download;
            if ((pressed & BtnCircle) && !m_stopping)
            {
                m_files->cancel();
                m_stopping = true;
            }
            return Outcome::Running;
        }
        if (!saveEdits(&error))
        {
            stopActivation("The online values could not be saved.", error, held);
            return Outcome::Running;
        }
        m_actStep = ActivateStep::Done;
        return Outcome::Running;
    case ActivateStep::Done:
        endActivation(held);
        return Outcome::Running;
    }
    return Outcome::Running;
}

bool Configurator::updateRequired() const
{
    for (const std::string& line : onlineUnmet())
        if (line.compare(0, 15, "Update required") == 0)
            return true;
    return false;
}

UpdateState Configurator::updateState() const
{
    if (!m_net || !UpdaterBuilt)
        return UpdateState::Unavailable;
    if (!m_netStatus.checks)
        return UpdateState::Checking;
    if (m_netStatus.available)
        return UpdateState::Available;
    return m_netStatus.checkError.empty() ? UpdateState::Latest : UpdateState::CheckFailed;
}

void Configurator::setUpdateNotice(const std::string& text, bool good)
{
    m_notice = text;
    m_noticeGood = good;
}

std::vector<std::string> Configurator::makeUnmet() const
{
    std::vector<ModView> views;
    std::vector<std::string> values;
    for (const Mod& mod : m_mods)
    {
        views.push_back(mod.view);
        values.push_back(mod.current);
    }
    online::Published published = m_published;
    if (m_netStatus.published)
        published = m_netStatus.values;
    // The install's records and files are read once, not for each change of a value: about 80 looks at the memory card.
    if (!m_packsChecked)
    {
        m_packsUnmet = m_packCheck ? m_packCheck() : std::vector<std::string>();
        m_packsChecked = true;
    }
    return cfgui::onlineUnmet(views, values, published, m_version.c_str(), m_packsUnmet);
}

void Configurator::setValue(std::string& current, const std::string& value)
{
    if (current == value)
        return;
    current = value;
    m_onlineKnown = false;
}

// What the Online tab and its tick show: made again only after a value, the username, the server's answer or the
// installed files changed, not for each frame.
const Configurator::Online& Configurator::online() const
{
    if (!m_onlineKnown)
    {
        m_onlineKnown = true;       // first: the makers below ask for parts of it
        m_online.unmet = makeUnmet();
        m_online.plan = makePlan();
        m_online.lines = makePlanLines(m_online.plan);
        m_online.problems = makeProblems();
        ++m_onlineMade;
    }
    return m_online;
}

std::vector<std::string> Configurator::makeProblems() const
{
    std::vector<std::string> problems = m_online.unmet;
    if (value("online_features") == "off")
        problems.push_back("Online features is off");
    if (m_usernames && !m_name.problem.empty())
        problems.push_back(m_name.problem);
    if (AccountsBuilt && m_usernames && m_name.problem.empty() && !m_name.account)
        problems.push_back(AccountMissing);
    if (!AccountsBuilt && m_usernames && m_name.problem.empty() && m_name.state != NameState::Free &&
        m_name.state != NameState::Yours)
        problems.push_back(NameUnchecked);
    if (m_netStatus.pings && !m_netStatus.reachable)
        problems.push_back(m_netStatus.xyz ? "nfsu2.xyz does not answer" : "The Vita server does not answer");
    return problems;
}

void Configurator::pollOnline(uint64_t nowUs)
{
    refreshName();
    if (!m_net)
        return;
    const OnlineNet::Status before = m_netStatus;
    m_netStatus = m_net->status();
    if (!before.pings != !m_netStatus.pings || before.reachable != m_netStatus.reachable || before.xyz != m_netStatus.xyz ||
        before.published != m_netStatus.published || before.values.min != m_netStatus.values.min ||
        before.values.set != m_netStatus.values.set || before.available != m_netStatus.available ||
        before.latest != m_netStatus.latest || before.checkError != m_netStatus.checkError || before.checks != m_netStatus.checks)
        m_onlineKnown = false;
    if (!AccountsBuilt && m_usernames && !m_nameAsked && m_name.state == NameState::Unknown)
    {
        m_nameAsked = true;
        m_usernames->verify();
    }
    if (!m_pinged || nowUs - m_pingAt >= OnlinePingEveryUs)
    {
        m_net->ping();
        m_pinged = true;
        m_pingAt = nowUs;
    }
    if (m_tab != Tab::Online && m_tab != Tab::Update)
        return;
    const bool due = !m_checked || nowUs - m_checkAt >= OnlineCheckEveryUs;
    if (UpdaterBuilt && due && (m_tabOpened || m_checked))
    {
        m_net->checkUpdates();
        m_checked = true;
        m_checkAt = nowUs;
    }
    m_tabOpened = false;
}

const StartText OnlineStartText = { "Online mode not available", StartOfflineLabel, StartSettingsLabel, StartFootnote };
const StartText PackStartText = { "Your car packs need updating", "Later", "Update now",
                                  "Uses the pack files already on this Vita and downloads only what is missing" };

std::vector<std::string> packStartLines(const std::vector<std::string>& packs)
{
    std::vector<std::string> lines = { "This update improves performance with the car packs you have switched on.",
                                       "Their cars are not in the game until they are updated.", "" };
    lines.insert(lines.end(), packs.begin(), packs.end());
    return lines;
}

bool startScreenNeeded(bool dismissed, bool onlineFeatures, const std::vector<std::string>& unmet)
{
    return !dismissed && onlineFeatures && !unmet.empty();
}

void OnlineStartScreen::begin(uint64_t)
{
    m_previous = 0;
    m_ignored = ~0u;
    m_touchDown = false;
}

StartChoice OnlineStartScreen::update(const Input& input, uint64_t)
{
    const uint32_t held = input.buttons;
    if (m_ignored == ~0u)
        m_ignored = held;
    m_ignored &= held;
    const uint32_t pressed = held & ~m_previous & ~m_ignored;
    m_previous = held;
    const bool released = m_touchDown && !input.touch;
    if (input.touch)
    {
        if (!m_touchDown)
        {
            m_touchStartX = input.touchX;
            m_touchStartY = input.touchY;
        }
        m_touchX = input.touchX;
        m_touchY = input.touchY;
    }
    m_touchDown = input.touch;
    for (int i = 0; released && i < 2; ++i)
    {
        if (startButtonRect(i).contains(m_touchStartX, m_touchStartY) && startButtonRect(i).contains(m_touchX, m_touchY))
            return i ? StartChoice::Settings : StartChoice::Offline;
    }
    if (pressed & BtnStart)
        return StartChoice::Settings;
    if (pressed & BtnCircle)
        return StartChoice::Offline;
    return StartChoice::Waiting;
}

}}

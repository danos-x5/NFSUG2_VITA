// NFSU2 Car Sound Tuner 1.2.0.1337's table loader and car mapping, rebuilt from the game's code (none of the mod's).

#include "car_sound.h"
#include "overlay.h"
#include <platform/log.h>
#include <recomp.h>
#include <cctype>
#include <cerrno>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <set>
#include <strings.h>

namespace ug2 { namespace carsound {

bool on = true;

namespace
{

typedef x86::reg32 reg32;

std::string s_game;
reg32 s_block = 0;
bool s_moved = false;
reg32 s_tables[TableCount] = {};
reg32 s_poolUsed = 0;
std::map<std::string, reg32> s_texts;
std::map<std::string, std::string> s_mappingFiles;     // lower-case car name: the file's relative path
std::map<int, int> s_mappings;                         // car type: its mapping, once read

bool space(unsigned char c)
{
    return c == ' ' || (c >= '\t' && c <= '\r') || (c >= 0x1c && c <= 0x1f) || c == 0x85 || c == 0xa0;
}

bool lineBreak(unsigned char c)
{
    return c == '\n' || c == '\r' || c == 0x0b || c == 0x0c || c == 0x1c || c == 0x1d || c == 0x1e || c == 0x85;
}

std::string strip(const std::string& text, bool left, bool right)
{
    size_t a = 0, b = text.size();
    while (left && a < b && space(text[a]))
        ++a;
    while (right && b > a && space(text[b - 1]))
        --b;
    return text.substr(a, b - a);
}

bool readText(const std::string& path, std::string* text)
{
    FILE* f = fopen(path.c_str(), "rb");
    if (!f)
        return false;
    char buf[4096];
    text->clear();
    for (size_t n; (n = fread(buf, 1, sizeof(buf), f)) > 0;)
        text->append(buf, n);
    const bool ok = !ferror(f);
    fclose(f);
    return ok;
}

std::string lower(std::string text)
{
    for (char& c : text)
        c = char(tolower(static_cast<unsigned char>(c)));
    return text;
}

reg32 poolText(const std::string& given)
{
    std::string text = given.substr(0, 254);
    if (text.size() != given.size())
        pf::logError("carsound: %s %s: a name longer than 254 characters is cut: %s", Name, Version, given.c_str());
    const auto found = s_texts.find(text);
    if (found != s_texts.end())
        return found->second;
    if (s_poolUsed + text.size() + 1 > PoolBytes)
    {
        pf::logError("carsound: %s %s: no room left for the name %s; the stock name stays", Name, Version, text.c_str());
        return 0;
    }
    const reg32 at = s_block + blockBytes() - PoolBytes + s_poolUsed;
    for (size_t i = 0; i <= text.size(); ++i)
        rc::st8(at + reg32(i), i < text.size() ? uint8_t(text[i]) : 0);
    s_poolUsed += reg32(text.size() + 1);
    s_texts[text] = at;
    return at;
}

// Two digits and .ini, any case: the mod's NN.ini.
int slotOf(const std::string& file)
{
    if (file.size() != 6 || !isdigit(static_cast<unsigned char>(file[0])) ||
        !isdigit(static_cast<unsigned char>(file[1])) || strcasecmp(file.c_str() + 2, ".ini") != 0)
        return -1;
    return (file[0] - '0') * 10 + (file[1] - '0');
}

// A CarSoundData folder's files by lower-case name, mod folder's included.
std::map<std::string, std::string> listFolder(const std::string& folder)
{
    std::map<std::string, std::string> files;
    const std::string relative = std::string(DataFolder) + folder + "/";
    if (DIR* dir = opendir((s_game + "/" + relative).c_str()))
    {
        while (dirent* e = readdir(dir))
            if (e->d_name[0] != '.')
                files[lower(e->d_name)] = relative + e->d_name;
        closedir(dir);
    }
    const std::string prefix = lower(relative);
    for (const auto& served : overlay::hostFiles())
        if (served.first.compare(0, prefix.size(), prefix) == 0 &&
            served.first.find('/', prefix.size()) == std::string::npos)
            files[served.first.substr(prefix.size())] = relative + served.first.substr(prefix.size());
    return files;
}

}

const std::vector<Table>& tables()
{
    static const std::vector<Table> t = {
        { "EngineData", "EngineData", 0x7f0de0, 0x7ed8f8, 0x4c, {
            { "MainRAMBankName", 's', nullptr, false }, { "AuxRAMBankName", 's', nullptr, false },
            { "CarID", 'i', nullptr, true }, { "GinsuAccel", 's', nullptr, false },
            { "UseDualGinsu", 'i', "Unk1", false }, { "GinsuDecelID", 'i', nullptr, true },
            { "AccelFromIdleID", 'i', nullptr, true }, { "MaxRPM", 'f', nullptr, false },
            { "MinRPM", 'f', nullptr, false }, { "AEMSVol", 'i', nullptr, false },
            { "GinsuAccelVol", 'i', nullptr, false }, { "AccelDeltaRPMThreshold", 'f', nullptr, false },
            { "AEMSMixLRPM", 'f', nullptr, false }, { "GinsuMixLRPM", 'f', nullptr, false },
            { "AEMSMixSRPM", 'f', nullptr, false }, { "GinsuMixSRPM", 'f', nullptr, false },
            { "UnkFloat1", 'f', nullptr, false }, { "UnkFloat2", 'f', nullptr, false }, { "Unk2", 'i', nullptr, false } },
          true },
        { "DualGinsu", "DualGinsu", 0x7f1aa8, 0x7ed8fc, 0x34, {
            { "GinsuDecelFileName", 's', nullptr, false }, { "AEMSDecelVol", 'i', nullptr, false },
            { "GinsuDecelVol", 'i', nullptr, false }, { "MinRPM", 'i', nullptr, false }, { "MaxRPM", 'i', nullptr, false },
            { "FadeIn", 'f', nullptr, false }, { "FadeOut", 'f', nullptr, false },
            { "DecelDeltaRPMThreshold", 'f', nullptr, false }, { "Unk0", 'i', nullptr, false },
            { "DecelAEMSMixLRPM", 'f', nullptr, false }, { "DecelGinsuMixLRPM", 'f', nullptr, false },
            { "DecelAEMSMixSRPM", 'f', nullptr, false }, { "DecelGinsuMixSRPM", 'f', nullptr, false } },
          true },
        { "CarDataMapping", nullptr, 0x7f2230, 0x7ed900, 0x30, {
            { "Stock.EngineData", 'i', nullptr, true }, { "Stock.ShiftPattern", 'i', nullptr, true },
            { "Stock.TurboDataSet", 'i', nullptr, true }, { "Street.EngineData", 'i', nullptr, true },
            { "Street.ShiftPattern", 'i', nullptr, true }, { "Street.TurboDataSet", 'i', nullptr, true },
            { "Pro.EngineData", 'i', nullptr, true }, { "Pro.ShiftPattern", 'i', nullptr, true },
            { "Pro.TurboDataSet", 'i', nullptr, true }, { "Extreme.EngineData", 'i', nullptr, true },
            { "Extreme.ShiftPattern", 'i', nullptr, true }, { "Extreme.TurboDataSet", 'i', nullptr, true } },
          true },
        { "ShiftPatterns", "ShiftPattern", 0x7f2860, 0x7ed904, 0x60, {
            { "BankName", 's', nullptr, false }, { "Unk1", 'i', nullptr, false }, { "UnkFloat1", 'f', nullptr, false },
            { "Unk2", 'i', nullptr, false }, { "Unk3", 'i', nullptr, false }, { "Unk4", 'i', nullptr, false },
            { "Unk5", 'i', nullptr, false }, { "Unk6", 'i', nullptr, false }, { "UnkFloat2", 'f', nullptr, false },
            { "Unk7", 'i', nullptr, false }, { "Unk8", 'i', nullptr, false }, { "Unk9", 'i', nullptr, false },
            { "Unk10", 'i', nullptr, false }, { "Unk11", 'i', nullptr, false }, { "Unk12", 'i', nullptr, false },
            { "Unk13", 'i', nullptr, false }, { "UnkFloat3", 'f', nullptr, false }, { "Unk14", 'i', nullptr, false },
            { "Unk15", 'i', nullptr, false }, { "Unk16", 'i', nullptr, false }, { "Unk17", 'i', nullptr, false },
            { "Unk18", 'i', nullptr, false }, { "Unk19", 'i', nullptr, false }, { "UnkFloat4", 'f', nullptr, false } },
          true },
        { "SweetnerDataSet", "Sweetner", 0x7f3040, 0x7ed90c, 0x0c, {
            { "SweetBank", 's', nullptr, false }, { "SputterVol", 'i', nullptr, false },
            { "ShiftSweetsVol", 'i', nullptr, false } },
          true },
        { "AccelFromIdle", "AccelTrans", 0x7f3248, 0x7ed910, 0x14, {
            { "UnkFloat1", 'f', nullptr, false }, { "Unk1", 'i', nullptr, false }, { "Unk2", 'i', nullptr, false },
            { "Unk3", 'i', nullptr, false }, { "Unk4", 'i', nullptr, false } },
          false },
        { "TurboDataSet", "Turbo", 0x7f3338, 0x7ed914, 0x18, {
            { "TurboBank", 's', nullptr, false }, { "TurboChargeVol", 'i', "Unk1", false },
            { "LowBoostBovVol", 'i', "Unk2", false }, { "HighBoostBovVol", 'i', "Unk3", false },
            { "UnkFloat1", 'f', nullptr, false }, { "ChargeTime", 'f', nullptr, false } },
          true },
    };
    return t;
}

const std::vector<Site>& sites()
{
    static const std::vector<Site> s = {
        // NFSU2 Car Sound Tuner 1.2.0.1337: CarDataMapping (CarPreSetup, EAXCar 0x479660), its ShiftPattern and
        // TurboDataSet columns (0x45C330, 0x45E670, 0x45EB30)
        { 0x4594c7, CarDataMapping, 0, 4 }, { 0x4796ad, CarDataMapping, 0, 4 }, { 0x45c379, CarDataMapping, 4, 4 },
        { 0x45e6bf, CarDataMapping, 4, 4 }, { 0x45eb9d, CarDataMapping, 8, 4 },
        // EngineData (CarPreSetup, 0x463F60 x2, 0x4698D0 x2, 0x476BD0, 0x479660)
        { 0x4594db, EngineData, 0, 4 }, { 0x4642c3, EngineData, 0, 4 }, { 0x46431a, EngineData, 0, 4 },
        { 0x469939, EngineData, 0, 4 }, { 0x469959, EngineData, 0, 4 }, { 0x476cd4, EngineData, 0, 4 },
        { 0x4796a3, EngineData, 0, 4 },
        // DualGinsu (CarPreSetup), ShiftPatterns (0x45C330, 0x45E670), SweetnerDataSet (0x45E670, 0x45F6E0), Turbo
        { 0x459509, DualGinsu, 0, 4 }, { 0x459526, DualGinsu, 0, 4 }, { 0x45c384, ShiftPatterns, 0, 4 },
        { 0x45e6cb, ShiftPatterns, 0, 4 }, { 0x45e6e4, SweetnerDataSet, 0, 4 }, { 0x45e6f1, SweetnerDataSet, 0, 4 },
        { 0x45f735, SweetnerDataSet, 0, 4 }, { 0x45f743, SweetnerDataSet, 0, 4 }, { 0x45eba7, TurboDataSet, 0, 4 },
        // sweetner id limit 43 -> 99; CarID clamp 60 -> 99 (0x461300, 0x4720D0, 0x4722B0, 0x47D920, 0x485130)
        { 0x45e6da, TableCount, 0, 1 }, { 0x45f72c, TableCount, 0, 1 },
        { 0x46137c, TableCount, 0, 1 }, { 0x461380, TableCount, 0, 4 }, { 0x4721bb, TableCount, 0, 1 },
        { 0x4721bf, TableCount, 0, 4 }, { 0x47239e, TableCount, 0, 1 }, { 0x4723a2, TableCount, 0, 4 },
        { 0x47d9e8, TableCount, 0, 1 }, { 0x47d9ec, TableCount, 0, 4 }, { 0x4851d7, TableCount, 0, 1 },
        { 0x4851db, TableCount, 0, 4 },
    };
    return s;
}

uint32_t blockBytes()
{
    uint32_t bytes = 0;
    for (const Table& t : tables())
        if (t.redirected)
            bytes += t.entry * Slots;
    return bytes + PoolBytes;
}

Ini parseIni(const std::string& text)
{
    Ini ini;
    std::map<std::string, std::string>* current = nullptr;
    size_t start = 0;
    while (start <= text.size())
    {
        size_t end = start;
        while (end < text.size() && !lineBreak(static_cast<unsigned char>(text[end])))
            ++end;
        std::string line = text.substr(start, end - start);
        start = end < text.size() && text[end] == '\r' && end + 1 < text.size() && text[end + 1] == '\n' ? end + 2
                                                                                                    : end + 1;
        line = line.substr(0, line.find(';'));
        const size_t slashes = line.rfind(" //");
        if (slashes != std::string::npos)
            line.erase(slashes);
        size_t bom = 0;
        while (bom < line.size() && (uint8_t(line[bom]) == 0xef || uint8_t(line[bom]) == 0xbb ||
                                     uint8_t(line[bom]) == 0xbf))
            ++bom;
        line = strip(line.substr(bom), true, true);
        if (line.empty())
            continue;
        if (line.front() == '[' && line.back() == ']' && line.size() >= 2)
        {
            current = &ini[strip(line.substr(1, line.size() - 2), true, true)];
            continue;
        }
        const size_t eq = line.find('=');
        const std::string key = strip(line.substr(0, eq), false, true);
        const std::string value = eq == std::string::npos ? std::string() : strip(line.substr(eq + 1), true, false);
        std::map<std::string, std::string>& section = current ? *current : ini[""];
        section.insert(std::make_pair(key, value));
    }
    return ini;
}

bool readIni(const std::string& path, Ini* ini)
{
    std::string text;
    if (!readText(path, &text))
        return false;
    *ini = parseIni(text);
    return true;
}

int parseInt(const std::string& text, int fallback)
{
    size_t i = 0;
    while (i < text.size() && space(text[i]))
        ++i;
    bool negative = false;
    if (i < text.size() && (text[i] == '+' || text[i] == '-'))
        negative = text[i++] == '-';
    long long value = 0;
    size_t digits = 0;
    if (i + 2 < text.size() && text[i] == '0' && (text[i + 1] == 'x' || text[i + 1] == 'X') &&
        isxdigit(static_cast<unsigned char>(text[i + 2])))
    {
        for (i += 2; i < text.size() && isxdigit(static_cast<unsigned char>(text[i])); ++i, ++digits)
            if (value <= (1ll << 40))
                value = value * 16 + (isdigit(static_cast<unsigned char>(text[i])) ? text[i] - '0'
                                                                                    : (tolower(text[i]) - 'a' + 10));
    }
    else
        for (; i < text.size() && isdigit(static_cast<unsigned char>(text[i])); ++i, ++digits)
            if (value <= (1ll << 40))
                value = value * 10 + (text[i] - '0');
    if (!digits)
        return fallback;
    if (negative)
        value = -value;
    return value >= INT_MIN && value <= INT_MAX ? int(value) : fallback;
}

float parseFloat(const std::string& text)
{
    size_t i = 0;
    while (i < text.size() && space(text[i]))
        ++i;
    const size_t from = i;
    if (i < text.size() && (text[i] == '+' || text[i] == '-'))
        ++i;
    size_t whole = 0, fraction = 0;
    while (i < text.size() && isdigit(static_cast<unsigned char>(text[i])))
        ++i, ++whole;
    if (i < text.size() && text[i] == '.')
    {
        ++i;
        while (i < text.size() && isdigit(static_cast<unsigned char>(text[i])))
            ++i, ++fraction;
    }
    if (!whole && !fraction)
        return 0.0f;
    if (i < text.size() && (text[i] == 'e' || text[i] == 'E'))
    {
        size_t j = i + 1;
        if (j < text.size() && (text[j] == '+' || text[j] == '-'))
            ++j;
        const size_t digits = j;
        while (j < text.size() && isdigit(static_cast<unsigned char>(text[j])))
            ++j;
        if (j > digits)
            i = j;
    }
    return float(strtod(text.substr(from, i - from).c_str(), nullptr));
}

std::string parseString(const std::string& given)
{
    std::string text = given;
    if (!text.empty() && (text.front() == '"' || text.front() == '\''))
        text.erase(0, 1);
    if (!text.empty() && (text.back() == '"' || text.back() == '\''))
        text.pop_back();
    return text;
}

int configure(const std::string& gameFolder, reg32 block)
{
    s_game = gameFolder;
    s_block = block;
    s_moved = false;
    s_poolUsed = 0;
    s_texts.clear();
    s_mappings.clear();
    s_mappingFiles.clear();
    for (const auto& f : listFolder(MappingFolder))
        if (f.first.size() > 4 && strcasecmp(f.first.c_str() + f.first.size() - 4, ".ini") == 0)
            s_mappingFiles[f.first.substr(0, f.first.size() - 4)] = f.second;
    int used = 0;
    std::map<int, std::map<int, std::string>> numbered;    // table: slot: relative path
    for (int t = 0; t < TableCount; ++t)
        for (const auto& f : listFolder(tables()[t].folder))
        {
            const int slot = slotOf(f.first);
            if (slot >= 0)
                numbered[t][slot] = f.second;
        }
    for (const auto& t : numbered)
        if (!tables()[t.first].redirected)
            // NFSU2 Car Sound Tuner 1.2.0.1337 AccelFromIdle: read by the mod, but no game reference moves to it
            pf::logInfo("carsound: %s %s: %u AccelFromIdle files have no effect, as with the mod", Name, Version,
                        unsigned(t.second.size()));
    reg32 at = block;
    for (int t = 0; t < TableCount; ++t)
    {
        const Table& table = tables()[t];
        s_tables[t] = table.redirected ? at : table.address;
        if (!table.redirected)
            continue;
        at += table.entry * Slots;
        const uint32_t count = rc::ld32(table.sizeInt) / table.entry;
        for (int slot = 0; slot < Slots; ++slot)
        {
            // NFSU2 Car Sound Tuner 1.2.0.1337 every table: entry i starts as stock entry i mod the stock count
            const reg32 entry = s_tables[t] + reg32(slot) * table.entry;
            const reg32 stock = table.address + (reg32(slot) % count) * table.entry;
            for (uint32_t b = 0; b < table.entry; b += 4)
                rc::st32(entry + b, rc::ld32(stock + b));
            const auto file = numbered[t].find(slot);
            if (file == numbered[t].end())
                continue;
            Ini ini;
            const std::string path = overlay::path(gameFolder, file->second);
            if (!readIni(path, &ini))
            {
                pf::logError("carsound: %s %s: %s cannot be read", Name, Version, path.c_str());
                continue;
            }
            ++used;
            for (size_t i = 0; i < table.fields.size(); ++i)
            {
                const Field& field = table.fields[i];
                std::string section = table.section ? table.section : "", key = field.key;
                if (!table.section)
                {
                    section = key.substr(0, key.find('.'));
                    key = key.substr(key.find('.') + 1);
                }
                const auto s = ini.find(section);
                if (s == ini.end())
                    continue;
                auto value = s->second.find(key);
                if (value == s->second.end() && field.oldKey)
                    value = s->second.find(field.oldKey);
                if (value == s->second.end())
                    continue;
                const reg32 address = entry + reg32(4 * i);
                if (field.kind == 's')
                {
                    if (const reg32 text = poolText(parseString(value->second)))
                        rc::st32(address, text);
                }
                else if (field.kind == 'f')
                {
                    const float f = parseFloat(value->second);
                    uint32_t bits;
                    memcpy(&bits, &f, 4);
                    rc::st32(address, bits);
                }
                else
                {
                    const int stockValue = int32_t(rc::ld32(address));
                    const int v = parseInt(value->second, stockValue);
                    if (field.id && (v < 0 || v >= Slots))
                        // NFSU2 Car Sound Tuner 1.2.0.1337: deviation (user, 5 Dec 2026): an id outside 0..99 keeps the stock entry's value, not a read past the table
                        pf::logError("carsound: %s %s: %s %s = %d is outside 0..%d; the stock value %d stays", Name,
                                     Version, file->second.c_str(), field.key, v, Slots - 1, stockValue);
                    else
                        rc::st32(address, reg32(v));
                }
            }
        }
    }
    s_moved = used > 0 || !s_mappingFiles.empty();
    if (!s_moved)
    {
        pf::logInfo("carsound: %s %s: no CarSoundData files, the game's tables stay", Name, Version);
        return 0;
    }
    for (const Site& site : sites())
    {
        // NFSU2 Car Sound Tuner 1.2.0.1337: every table reference moves to its copy, the two limits become 99
        const reg32 value = site.table == TableCount ? Limit : s_tables[site.table] + site.column;
        if (site.bytes == 1)
            rc::st8(site.address, uint8_t(value));
        else
            rc::st32(site.address, value);
    }
    pf::logInfo("carsound: %s %s: %d table files, %u car mapping files, tables at 0x%08x", Name, Version, used,
                unsigned(s_mappingFiles.size()), block);
    return used + int(s_mappingFiles.size());
}

bool moved()
{
    return s_moved;
}

reg32 tableAddress(int table)
{
    return s_tables[table];
}

int mapping(int carType, const std::string& carName, int gameValue)
{
    const auto known = s_mappings.find(carType);
    if (known != s_mappings.end())
        return known->second;
    int value = gameValue;
    const auto file = s_mappingFiles.find(lower(carName));
    Ini ini;
    if (file != s_mappingFiles.end() && readIni(overlay::path(s_game, file->second), &ini))
    {
        const auto section = ini.find(MappingSection);
        if (section != ini.end() && section->second.count(MappingKey))
        {
            // NFSU2 Car Sound Tuner 1.2.0.1337 CarTypeMapping: [CarTypeMapping] CarDataMapping, the game's value by default; deviation: read once per car type
            value = parseInt(section->second.at(MappingKey), gameValue);
            if (value < 0 || value >= Slots)
            {
                // NFSU2 Car Sound Tuner 1.2.0.1337: deviation (user, 5 Dec 2026): a mapping outside 0..99 is the game's
                pf::logError("carsound: %s %s: %s CarDataMapping = %d is outside 0..%d; the game's %d stays", Name,
                             Version, file->second.c_str(), value, Slots - 1, gameValue);
                value = gameValue;
            }
            else
                pf::logInfo("carsound: %s: mapping %d (the game's %d)", carName.c_str(), value, gameValue);
        }
    }
    s_mappings[carType] = value;
    return value;
}

}}

// Car packs on the Mods tab: which cars of mods/carpacks are installed and on, what Save must rebuild, and which
// pack's switch owns that work.

#include "carpack.h"
#include "../unlimiter/unlimiter.h"
#include <overlay.h>
#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace ug2 { namespace carpack {

namespace
{

std::vector<const PackMod*>& registered()
{
    static std::vector<const PackMod*> list;
    return list;
}

struct Want
{
    const PackMod* mod;
    overlay::Cars cars;
};

// The packs with chosen cars, in install order.
std::vector<Want> desired(const std::string& gameFolder, const mods::Values& values)
{
    std::vector<Want> out;
    for (const PackMod* mod : packs())
    {
        const overlay::Cars cars = mod->chosen(gameFolder, values);
        if (!cars.empty())
            out.push_back({ mod, cars });
    }
    return out;
}

// Every pack with all its cars, as online play needs.
bool fullSet(const std::vector<Want>& want)
{
    if (want.size() != packs().size())
        return false;
    for (size_t i = 0; i < want.size(); ++i)
        if (want[i].mod != packs()[i] || want[i].cars.size() != want[i].mod->pack().cars.size())
            return false;
    return true;
}

// Save must install mods/carpacks anew.
bool rebuild(const std::string& gameFolder, const std::vector<Want>& want)
{
    if (want.empty())
        return false;
    const overlay::Status s = overlay::status(gameFolder, overlay::StackFolder);
    if (!s.installed() || s.stamp.packs.size() != want.size())
        return true;
    for (const Want& w : want)
        if (overlay::packCars(s.stamp, w.mod->pack().name) != w.cars)
            return true;
    for (size_t i = 0; fullSet(want) && i < want.size(); ++i)
        if (s.stamp.packs[i].name != want[i].mod->pack().name)
            return true;
    return false;
}

// The pack whose switch starts Save's work, or null.
const PackMod* owner(const std::string& gameFolder, const mods::Values& values)
{
    const PackMod* first = nullptr;
    for (const PackMod* mod : packs())
        if (!first && mod->chosen(gameFolder, values) != on(gameFolder, mod->pack().name))
            first = mod;
    const std::vector<Want> want = desired(gameFolder, values);
    if (!first && !want.empty() && fullSet(want) && rebuild(gameFolder, want))
        first = want.front().mod;
    if (!first)
        return nullptr;
    if (rebuild(gameFolder, want))
        for (const Want& w : want)
            if (!w.mod->data(gameFolder))
                return w.mod;
    return first;
}

}

const std::vector<PinnedFile>& stockFiles()
{
    static const std::vector<PinnedFile> files = {
        { "GLOBAL/GLOBALA.BUN", 145408, "4f4caf5ad736ff724eef86c05fe8d245555c660f4816de470cdf01afd41b1949", -1 },
        { "GLOBAL/GlobalB.lzc", 5145778, "ad015fdb24e3bfce3aff8bcdfbbef3cb981b524115884a8eed4bf3ce4a2d6e90", -1 },
        { "FRONTEND/FrontB.lzc", 1750771, "813e8f966ca9af9a5374454199b3a1e57460ff9374a8c3cc7822bfbcd017418e", -1 },
        { "LANGUAGES/Labels.bin", 141432, "f215305ca795bfac08b4f21631ad0082ed08a4257c1484ed371c11973c79f18c", -1 },
        { "LANGUAGES/English.bin", 270456, "86cc5bdb5ca051b2fcb01e953fb6216520df5978c521fbeeec0ba3158e9a4448", -1 },
        { "LANGUAGES/Spanish.bin", 280312, "fbd150a3f6df6e9eacd177f0fdc77489ce7997d1744cce018b8f178d2a0638e7", -1 },
        { "LANGUAGES/Chinese.bin", 101752, "7815ed19bbe198fe0186d78e0c013b7db211e46565f6204babcc887167a70d40", -1 },
        { "LANGUAGES/Danish.bin", 268408, "6bdb2dd00125a0bb759b86682e35e1bf960ce2309917fe8e91b7c81702872cd5", -1 },
        { "LANGUAGES/Dutch.bin", 277240, "872f0c369d68cb1ee537d47bb867c6b3e03187e1fe6c67ebc3dd5fd719c7af85", -1 },
        { "LANGUAGES/French.bin", 287352, "6734bbd0b3892f1daa39d9adb7d0c6ea489ff26bb33191941e5e40226e6c0c48", -1 },
        { "LANGUAGES/German.bin", 284024, "df6205476103994b1e9e6e3b3d9fe13ec4bf66d72a42cc0b5d4fed9356cd2b99", -1 },
        { "LANGUAGES/Italian.bin", 265848, "bd934d3bc35d8bfb374ac51f14cb67b3678c74a366efc1aba8c49d2e3c01db8b", -1 },
        { "LANGUAGES/Korean.bin", 218616, "88f8cbc56bd5383f2416d2159534988ea32a2b1d034374a6b1e2e3671d60d4ba", -1 },
        { "LANGUAGES/Swedish.bin", 267512, "2bf947e5988dd21d21758dd18ff4fb2a3e3fac0955d60862e1d7958c55faf597", -1 },
    };
    return files;
}

const std::vector<std::string>& globalBKeys()
{
    static const std::vector<std::string> keys = {
        "ARC_WINDOWHIGHLIGHTS_A_Y_NR2",     // a GlobalB texture Nikki names from the list, not its own name field
    };
    return keys;
}

uint64_t stackBytes(const std::vector<std::pair<const Pack*, overlay::Cars>>& stack)
{
    uint64_t shared = 0, cars = 0;
    for (const auto& p : stack)
    {
        shared = std::max(shared, p.first->sharedBytes);
        cars += installBytes(*p.first, p.second) - p.first->sharedBytes;
    }
    return shared + cars + (stack.empty() ? 0 : StackGrowthBytes * (stack.size() - 1));
}

SettingsFile unlimiterSettings()
{
    SettingsFile unl;
    unl.path = unlimiter::IniPath;
    // NFSU2 Unlimiter 3.1.1.1337 every key: user decision: its shipped value (Extra Customization on, as on the PC)
    for (const mods::IniKey& k : mods::source(mods::Unlimiter).keys)
    {
        // NFSU2 Unlimiter 3.1.1.1337 [Fixes] DisappearingWheelsFix: deviation (user, 30 Nov): 0, no open-wheel cars
        const bool wheels = !strcmp(k.section, unlimiter::FixesSection) &&
                            !strcmp(k.key, unlimiter::DisappearingWheelsFixKey);
        unl.lines.push_back({ k.section, k.key, wheels ? "0" : k.def });
    }
    return unl;
}

std::vector<mods::FileLocation> archiveFiles(const std::string& top, const std::vector<PinnedFile>& files)
{
    std::vector<mods::FileLocation> out;
    for (const PinnedFile& f : files)
        out.push_back({ top + f.path, f.path, f.size, f.sha256 });
    return out;
}

uint64_t installBytes(const Pack& pack, const overlay::Cars& cars)
{
    uint64_t total = pack.sharedBytes;
    for (const PinnedFile& f : pack.files)
        total += f.car >= 0 && size_t(f.car) < pack.cars.size() && cars.count(pack.cars[size_t(f.car)]) ? f.size : 0;
    return total;
}

PackMod::PackMod(const mods::Info& info, std::vector<mods::IniKey> keys, std::vector<mods::Feature> features,
                 mods::Download download, Pack pack)
    : Mod(info, std::move(keys), std::move(features), mods::Install::ModFolder, std::move(download)),
      m_pack(std::move(pack))
{
    registered().push_back(this);
}

int PackMod::car(const mods::Feature& feature) const
{
    for (size_t i = 0; i < features.size() && i < m_pack.cars.size(); ++i)
        if (features[i].id == feature.id)
            return int(i);
    return -1;
}

bool PackMod::unlockRow(const mods::Feature& feature) const
{
    return features.size() > m_pack.cars.size() && features[m_pack.cars.size()].id == feature.id;
}

bool PackMod::unlocked(const std::string& gameFolder, const mods::Values& values) const
{
    for (const auto& v : values)
        if (features.size() > m_pack.cars.size() && features[m_pack.cars.size()].id == v.first)
            return atof(v.second.c_str()) != 0;
    overlay::Cars cars;
    std::string why;
    bool on = false;
    return overlay::readCars(overlay::modFolder(gameFolder, m_pack.name), &cars, &why, &on) && on;
}

overlay::Cars PackMod::chosen(const std::string& gameFolder, const mods::Values& values) const
{
    overlay::Cars cars = on(gameFolder, m_pack.name);
    for (const auto& v : values)
        for (size_t i = 0; i < features.size() && i < m_pack.cars.size(); ++i)
            if (features[i].id == v.first)
            {
                if (atof(v.second.c_str()) != 0)
                    cars.insert(m_pack.cars[i]);
                else
                    cars.erase(m_pack.cars[i]);
            }
    return cars;
}

bool PackMod::data(const std::string& gameFolder) const
{
    return Mod::status(gameFolder, mods::Check::Quick) == mods::Status::Ready;
}

mods::Status PackMod::status(const std::string& gameFolder, mods::Check check) const
{
    const mods::Status files = Mod::status(gameFolder, check);
    return files == mods::Status::Ready && !outdated(gameFolder, m_pack.name).empty() ? mods::Status::Outdated : files;
}

pf::TextFile PackMod::settingsFile(const std::string& gameFolder) const
{
    return installed(gameFolder, m_pack.name).empty() ? pf::TextFile::Missing : pf::TextFile::Readable;
}

mods::State PackMod::read(const mods::Feature& feature, const std::string& gameFolder) const
{
    const overlay::Cars cars = on(gameFolder, m_pack.name);
    const int index = car(feature);
    mods::State s;
    s.iniFound = !cars.empty();
    s.keyFound = true;
    s.value = unlockRow(feature) ? unlocked(gameFolder, {}) : index >= 0 && cars.count(m_pack.cars[size_t(index)]);
    s.on = s.value != 0;
    return s;
}

std::string PackMod::notice(const mods::Feature& feature, const std::string& gameFolder) const
{
    const int index = car(feature);
    return index >= 0 && outdated(gameFolder, m_pack.name).count(m_pack.cars[size_t(index)])
               ? "Installed by " + installedBy(gameFolder) + ": off until Save rebuilds it." : std::string();
}

bool PackMod::met(const mods::Feature& feature, const std::string& gameFolder, const mods::Values& values) const
{
    if (unlockRow(feature))
        return true;
    const std::vector<Want> want = desired(gameFolder, values);
    if (!rebuild(gameFolder, want))
        return true;
    for (const Want& w : want)
        if (w.mod == this)
            return data(gameFolder);
    return true;
}

bool PackMod::changed(const std::string& gameFolder, const mods::Values& values) const
{
    const PackMod* first = owner(gameFolder, values);
    return first == this || (!first && unlocked(gameFolder, values) != unlocked(gameFolder, {}));
}

uint64_t PackMod::buildBytes(const std::string& gameFolder, const mods::Values& values) const
{
    const std::vector<Want> want = desired(gameFolder, values);
    if (!rebuild(gameFolder, want))
        return 0;
    std::vector<std::pair<const Pack*, overlay::Cars>> stack;
    for (const Want& w : want)
        stack.push_back({ &w.mod->pack(), w.cars });
    return stackBytes(stack);
}

CarSwitch::CarSwitch(const char* mod, const char* name, const char* pack, const char* stateFile, const char* car,
                     const char* data)
    : Setting(mod, name, stateFile, "Cars", car, modreq::Kind::Bool, "0", "1", "0"), m_pack(pack), m_data(data)
{
}

bool CarSwitch::requirementsMet(const std::string& gameFolder) const
{
    const PackMod* mod = find(m_pack);
    return mod && mod->data(gameFolder);
}

std::string CarSwitch::requirementsString(const std::string&) const
{
    return std::string("the pack's files must be in ") + m_data + "; switching a car on downloads them";
}

const std::vector<const PackMod*>& packs()
{
    static const std::vector<const PackMod*> list = [] {
        for (int id = 0; id < mods::SourceCount; ++id)
            mods::source(mods::SourceId(id));
        std::vector<const PackMod*> out;
        for (const modreq::CarSet& set : modreq::carSets())
            for (const PackMod* mod : registered())
                if (mod->pack().name == set.name)
                    out.push_back(mod);
        return out;
    }();
    return list;
}

const PackMod* find(const std::string& name)
{
    for (const PackMod* mod : packs())
        if (mod->pack().name == name)
            return mod;
    return nullptr;
}

overlay::Cars installed(const std::string& gameFolder, const std::string& pack)
{
    const overlay::Status s = overlay::status(gameFolder, overlay::StackFolder);
    return s.installed() ? overlay::packCars(s.stamp, pack) : overlay::Cars();
}

overlay::Cars on(const std::string& gameFolder, const std::string& pack)
{
    const overlay::Status s = overlay::status(gameFolder, overlay::StackFolder);
    return s.usable() ? overlay::packCars(s.stamp, pack) : overlay::Cars();
}

overlay::Cars outdated(const std::string& gameFolder, const std::string& pack)
{
    const overlay::Status s = overlay::status(gameFolder, overlay::StackFolder);
    overlay::Cars cars = s.outdated ? overlay::packCars(s.stamp, pack) : overlay::Cars();
    const overlay::Status own = overlay::status(gameFolder, pack);
    if (own.replaced && own.complete)
        for (const std::string& car : overlay::stampCars(own.stamp))
            cars.insert(car);
    return cars;
}

overlay::Cars lapsed(const std::string& gameFolder, const std::string& pack)
{
    const overlay::Cars old = outdated(gameFolder, pack);
    overlay::Cars chosen, cars;
    std::string why;
    if (old.empty() || !overlay::readCars(overlay::modFolder(gameFolder, pack), &chosen, &why))
        return cars;
    for (const std::string& car : chosen)
        if (old.count(car))
            cars.insert(car);
    return cars;
}

std::string installedBy(const std::string& gameFolder)
{
    overlay::Stamp stamp;
    const bool read = overlay::readStamp(overlay::modFolder(gameFolder, overlay::StackFolder), &stamp, nullptr);
    return read && !stamp.port.empty() ? "version " + stamp.port : "0.9.8 or older";
}

Lapsed lapsed(const std::string& gameFolder)
{
    Lapsed out;
    out.by = installedBy(gameFolder);
    for (const PackMod* mod : packs())
    {
        const overlay::Cars cars = lapsed(gameFolder, mod->pack().name);
        const size_t before = out.features.size();
        for (const mods::Feature& feature : mod->features)
        {
            const int index = mod->car(feature);
            if (index >= 0 && cars.count(mod->pack().cars[size_t(index)]))
                out.features.push_back(int(feature.id));
        }
        if (out.features.size() != before)
            out.packs.push_back(mod->pack().title);
    }
    return out;
}

}}

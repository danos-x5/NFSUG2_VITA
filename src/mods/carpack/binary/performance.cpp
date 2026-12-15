// Darius PerformanceConfigManager Assemble/Disassemble (MIT) for the Binary port; the donor of a car without a table is
// chosen by the caller, where Darius picks a random racer.
#include "performance.h"
#include "padding.h"

namespace ug2 { namespace bin {

namespace {

const uint32_t TableId = 0x34A31, ExtremaId = 0x34A32, CurvesId = 0x34A33;
const uint32_t ExtremaBytes = 0x78, CurveBytes = 0x10C, CurveCount = 4, EntryBytes = 0x10, MaxEntries = 64;

bool fail(std::string* error, const std::string& text)
{
    *error = text;
    return false;
}

class PerformanceConfigs : public Manager
{
public:
    PerformanceConfigs(CarLister cars, SetupDonor donor) : m_cars(std::move(cars)), m_donor(std::move(donor)) {}
    const char* name() const override { return "PerformanceConfigs"; }
    bool contains(const std::string& collection) const override { return find(collection) >= 0; }

    bool disassemble(const Bytes& file, const std::vector<size_t>& offsets, std::string* error) override
    {
        const std::vector<CarEntry> cars = m_cars();
        for (size_t off : offsets)
        {
            Reader r(file);
            r.seek(off);
            if (r.u32() != PerformanceConfigsId)
                continue;
            const size_t end = r.pos() + 4 + r.u32();
            size_t index = 0;
            while (r.ok() && r.pos() + 8 <= end)
            {
                const uint32_t id = r.u32(), size = r.u32();
                const size_t next = r.pos() + size;
                if (id == TableId)
                {
                    const uint32_t count = r.u32();
                    if (count < 1 || count > MaxEntries || 4 + count * EntryBytes > size)
                        return fail(error, "PerformanceConfigs table " + std::to_string(index) + " has " +
                                    std::to_string(count) + " setups");
                    r.seek(r.pos() - 4);
                    Table t{ index < cars.size() ? cars[index].name : "TABLE_" + std::to_string(index),
                             r.bytes(4 + count * EntryBytes) };
                    if (find(t.name) < 0)
                        m_tables.push_back(std::move(t));
                    ++index;
                }
                else if (id == ExtremaId && m_extrema.empty())
                    m_extrema = r.bytes(std::min<uint32_t>(size, ExtremaBytes) / 8 * 8);
                else if (id == CurvesId && m_curves.empty())
                    m_curves = r.bytes(size / CurveBytes * CurveBytes);
                r.seek(next);
            }
            if (!r.ok())
                return fail(error, "PerformanceConfigs block runs past the end of the file");
        }
        return true;
    }

    bool assemble(Writer& w, const std::string& mark, std::string* error) override
    {
        if (m_tables.empty() && m_extrema.empty() && m_curves.empty())
            return true;
        if (m_extrema.size() != ExtremaBytes)
            return fail(error, "PerformanceConfig chunk needs its PhysicsExtremas");
        if (m_curves.size() != CurveCount * CurveBytes)
            return fail(error, "PerformanceConfig chunk needs 4 ClassAccelerationCurve collections (CLASS_0 to CLASS_3)");
        const std::vector<CarEntry> cars = m_cars();
        std::vector<Bytes> tables;
        for (const CarEntry& car : cars)
        {
            const int at = find(car.name);
            if (at >= 0)
            {
                tables.push_back(m_tables[size_t(at)].data);
                continue;
            }
            // Darius 1.7.1 PerformanceConfigManager: a car without a table copies a racer's (Darius: a random one)
            const int from = donor(cars, car.name);
            tables.push_back(from >= 0 ? m_tables[size_t(from)].data : empty());
        }
        uint32_t size = 8 + ExtremaBytes + 8 + CurveCount * CurveBytes;
        for (const Bytes& t : tables)
            size += 8 + uint32_t(t.size());
        Alignment a;
        a.align = 0x80;
        generatePadding(w, mark, a);
        w.u32(PerformanceConfigsId);
        w.u32(size);
        for (const Bytes& t : tables)
        {
            w.u32(TableId);
            w.u32(uint32_t(t.size()));
            w.bytes(t);
        }
        w.u32(ExtremaId);
        w.u32(ExtremaBytes);
        w.bytes(m_extrema);
        w.u32(CurvesId);
        w.u32(CurveCount * CurveBytes);
        w.bytes(m_curves);
        return true;
    }

private:
    struct Table
    {
        std::string name;
        Bytes data;
    };

    static Bytes empty()
    {
        Bytes b(4 + EntryBytes, 0);
        b[0] = 1;
        return b;
    }

    int find(const std::string& name) const
    {
        for (size_t i = 0; i < m_tables.size(); ++i)
            if (m_tables[i].name.size() == name.size() &&
                std::equal(name.begin(), name.end(), m_tables[i].name.begin(),
                           [](char a, char b) { return toupper(uint8_t(a)) == toupper(uint8_t(b)); }))
                return int(i);
        return -1;
    }

    // A racer's table with setups of its own: the chosen donor, else the first.
    int donor(const std::vector<CarEntry>& cars, const std::string& car) const
    {
        const std::string wanted = m_donor ? m_donor(car) : std::string();
        int first = -1;
        for (const CarEntry& c : cars)
        {
            const int at = find(c.name);
            if (!c.racer || at < 0 || m_tables[size_t(at)].data == empty())
                continue;
            if (first < 0)
                first = at;
            if (!wanted.empty() && c.name == wanted)
                return at;
        }
        return first;
    }

    CarLister m_cars;
    SetupDonor m_donor;
    std::vector<Table> m_tables;
    Bytes m_extrema, m_curves;
};

}

std::unique_ptr<Manager> makePerformanceConfigs(CarLister cars, SetupDonor donor)
{
    return std::unique_ptr<Manager>(new PerformanceConfigs(std::move(cars), std::move(donor)));
}

} }

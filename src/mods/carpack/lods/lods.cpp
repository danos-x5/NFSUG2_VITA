// Pack cars' copied lower models rebuilt from model A (lods.h): solids found through the offset table, simplified,
// packed and written over their old blocks.
#include "lods.h"
#include "../workers.h"
#include "../binary/lz.h"
#include "../meshopt/meshoptimizer.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <vector>

namespace ug2 { namespace carpack { namespace lods {

using bin::Bytes;

namespace {

const uint32_t SolidList = 0x80134000, ListHeader = 0x80134001, OffsetTable = 0x00134004, Solid = 0x80134010,
               SolidHeader = 0x00134011, Mesh = 0x80134100, MeshHeader = 0x00134900, Vertices = 0x00134B01,
               Groups = 0x00134B02, Indices = 0x00134B03;
const uint32_t PackedBlock = 0x100;     // offset table flags: the block is compressed
const size_t EntryBytes = 24, GroupBytes = 60, Stride = 36, MeshHeaderBytes = 68, NameAt = 0xA4, NameBytes = 28;
const size_t SolidTris = 0x14, MeshGroups = 0x10, MeshTris = 0x24, MeshVerts = 0x34, GroupCount = 12, GroupStart = 52;
const size_t MaxHeaderBytes = 4 << 20, MaxSolidBytes = 64 << 20;
const unsigned MinTris = 12;            // smaller models A keep their copies
const float CopyShare = 0.85f;          // a lower model with this share of A's triangles is a copy
const float KitGate = 0.5f;             // the default kit's copied share that marks a car without lower models
const float NormalWeight = 0.5f, UvWeight = 0.5f;

uint32_t get32(const uint8_t* p)
{
    uint32_t v;
    memcpy(&v, p, 4);
    return v;
}
void put32(uint8_t* p, uint32_t v) { memcpy(p, &v, 4); }
size_t alignUp(size_t v, size_t a) { return (v + a - 1) & ~(a - 1); }

struct Chunk
{
    uint32_t id;
    size_t at, body, end;
};

bool children(const uint8_t* b, size_t begin, size_t end, std::vector<Chunk>* out)
{
    for (size_t at = begin; at < end;)
    {
        if (end - at < 8)
            return false;
        const uint32_t size = get32(b + at + 4);
        if (size > end - at - 8)
            return false;
        out->push_back({ get32(b + at), at, at + 8, at + 8 + size });
        at += 8 + size;
    }
    return true;
}

// A solid's header and mesh, offsets into its bytes; payloads aligned as the game's loader finds them.
struct SolidView
{
    size_t header = 0, meshAt = 0, headerEnd = 0, meshHeader = 0, meshHeaderEnd = 0;
    size_t vertices = 0, groups = 0, indices = 0, indexCount = 0;
    unsigned vertexCount = 0, groupCount = 0;
    int order[4] = {};          // the mesh chunks in file order: 0 header, 1 vertices, 2 groups, 3 indices
};

bool view(const Bytes& b, SolidView* v, std::string* why)
{
    if (b.size() < 8 || get32(&b[0]) != Solid || get32(&b[4]) != b.size() - 8)
        return (*why = "not a solid", false);
    std::vector<Chunk> top, mesh;
    if (!children(b.data(), 8, b.size(), &top))
        return (*why = "damaged solid", false);
    const Chunk* header = nullptr;
    for (const Chunk& c : top)
        if (c.id == SolidHeader)
            header = &c;
    if (!header || top.back().id != Mesh || alignUp(header->body, 16) + NameAt + NameBytes > header->end)
        return (*why = "no header, or the mesh is not the solid's last chunk", false);
    v->header = alignUp(header->body, 16);
    v->headerEnd = header->end;
    v->meshAt = top.back().at;
    const uint32_t kinds[4] = { MeshHeader, Vertices, Groups, Indices };
    const Chunk* part[4] = {};
    if (!children(b.data(), top.back().body, top.back().end, &mesh) || mesh.size() != 4)
        return (*why = "mesh chunks other than header, vertices, groups and indices", false);
    for (size_t i = 0; i < 4; ++i)
        for (size_t k = 0; k < 4; ++k)
            if (mesh[i].id == kinds[k] && !part[k])
            {
                part[k] = &mesh[i];
                v->order[i] = int(k);
            }
    if (!part[0] || !part[1] || !part[2] || !part[3])
        return (*why = "mesh chunks other than header, vertices, groups and indices", false);
    v->meshHeader = alignUp(part[0]->body, 16);
    v->meshHeaderEnd = part[0]->end;
    v->vertices = alignUp(part[1]->body, 0x80);
    v->groups = alignUp(part[2]->body, 16);
    v->indices = alignUp(part[3]->body, 16);
    if (v->meshHeader + MeshHeaderBytes > part[0]->end || v->vertices > part[1]->end || v->groups > part[2]->end ||
        v->indices > part[3]->end)
        return (*why = "damaged mesh", false);
    v->groupCount = get32(&b[v->meshHeader + MeshGroups]);
    v->vertexCount = get32(&b[v->meshHeader + MeshVerts]);
    v->indexCount = (part[3]->end - v->indices) / 2;
    if (uint64_t(v->vertexCount) * Stride > part[1]->end - v->vertices ||
        uint64_t(v->groupCount) * GroupBytes > part[2]->end - v->groups || v->vertexCount > 0x10000 || !v->groupCount)
        return (*why = "vertices or groups beyond their chunks, or not 36-byte vertices", false);
    for (unsigned g = 0; g < v->groupCount; ++g)
    {
        const uint8_t* e = &b[v->groups + g * GroupBytes];
        const uint32_t count = get32(e + GroupCount), start = get32(e + GroupStart);
        if (count % 3 || start > v->indexCount || count > v->indexCount - start)
            return (*why = "a group's indices beyond the index chunk", false);
        for (uint32_t i = 0; i < count; ++i)
        {
            uint16_t index;
            memcpy(&index, &b[v->indices + 2 * (start + i)], 2);
            if (index >= v->vertexCount)
                return (*why = "an index beyond the vertices", false);
        }
    }
    return true;
}

// Appends a chunk: 0x11 filler aligns the payload; size rounded to 4.
void child(Bytes* o, uint32_t id, size_t align, const uint8_t* payload, size_t size)
{
    const size_t at = o->size();
    o->resize(at + 8);
    put32(&(*o)[at], id);
    o->resize(alignUp(at + 8, align), 0x11);
    o->insert(o->end(), payload, payload + size);
    o->resize(alignUp(o->size(), 4), 0);
    put32(&(*o)[at + 4], uint32_t(o->size() - at - 8));
}

void keep(Report* r, const std::string& name, const std::string& why)
{
    ++r->kept;
    if (r->firstKept.empty())
        r->firstKept = name + ": " + why;
}

bool readAt(FILE* f, uint64_t at, uint8_t* out, size_t n)
{
    return fseeko(f, off_t(at), SEEK_SET) == 0 && fread(out, 1, n, f) == n;
}

bool writeAt(FILE* f, uint64_t at, const uint8_t* data, size_t n)
{
    return fseeko(f, off_t(at), SEEK_SET) == 0 && fwrite(data, 1, n, f) == n;
}

bool copyFile(FILE* in, uint64_t size, FILE* out)
{
    std::vector<uint8_t> buf(1 << 16);
    if (fseeko(in, 0, SEEK_SET) != 0)
        return false;
    for (uint64_t left = size; left;)
    {
        const size_t n = size_t(std::min<uint64_t>(left, buf.size()));
        if (fread(buf.data(), 1, n, in) != n || fwrite(buf.data(), 1, n, out) != n)
            return false;
        left -= n;
    }
    return true;
}

struct Entry
{
    size_t at;                  // in the header chunk's bytes
    uint32_t hash, offset, packed, unpacked, flags;
    std::string name;
    unsigned tris = 0;
    bool ok = false;
};

bool solidOf(FILE* f, const Entry& e, Bytes* out, std::string* why)
{
    if (e.packed > MaxSolidBytes || e.unpacked > MaxSolidBytes)
        return (*why = "a solid too large", false);
    Bytes raw(e.packed);
    if (!readAt(f, e.offset, raw.data(), raw.size()))
        return (*why = "a solid beyond the file", false);
    if (!(e.flags & PackedBlock))
    {
        *out = std::move(raw);
        return true;
    }
    if (!bin::unpack(raw.data(), raw.size(), out) || out->size() != e.unpacked)
        return (*why = "a damaged packed solid", false);
    return true;
}

// A part's models: entries of model A to D, -1 where missing.
struct Family
{
    std::string stem;
    int lod[4] = { -1, -1, -1, -1 };
};

// Solids by name; cut names take letters from consecutive hashes.
std::vector<Family> families(const std::vector<Entry>& entries)
{
    std::map<std::string, std::vector<size_t>> byStem;
    for (size_t i = 0; i < entries.size(); ++i)
    {
        if (!entries[i].ok)
            continue;
        const std::string& n = entries[i].name;
        const bool lettered = n.size() > 2 && n[n.size() - 2] == '_' && n.back() >= 'A' && n.back() <= 'D';
        byStem[lettered ? n.substr(0, n.size() - 2) : n].push_back(i);
    }
    std::vector<Family> out;
    for (auto& s : byStem)
    {
        std::vector<size_t>& list = s.second;
        std::sort(list.begin(), list.end(), [&](size_t a, size_t b) { return entries[a].hash < entries[b].hash; });
        for (size_t first = 0; first < list.size();)
        {
            size_t last = first + 1;
            while (last < list.size() && last - first < 4 && entries[list[last]].hash == entries[list[last - 1]].hash + 1)
                ++last;
            Family f;
            f.stem = s.first;
            bool good = true;
            for (size_t k = first; k < last; ++k)
            {
                const std::string& n = entries[list[k]].name;
                const char letter = char('A' + (k - first));
                if (n.size() == s.first.size() + 2 && n.back() != letter)
                    good = false;
                f.lod[k - first] = int(list[k]);
            }
            if (good)
                out.push_back(f);
            first = last;
        }
    }
    return out;
}

bool defaultKit(const std::string& stem)
{
    return (stem.size() >= 5 && stem.compare(stem.size() - 5, 5, "_BASE") == 0) ||
           stem.find("_KIT00_") != std::string::npos;
}

} // namespace

bool simplifySolid(const Bytes& b, unsigned target, float error, bool permissive, Bytes* out, MeshStats* stats,
                   std::string* why)
{
    SolidView v;
    if (!view(b, &v, why))
        return false;
    const unsigned V = v.vertexCount;
    std::vector<float> positions(size_t(V) * 3), attributes(size_t(V) * 5);
    for (unsigned i = 0; i < V; ++i)
    {
        float f[9];
        memcpy(f, &b[v.vertices + i * Stride], 24);
        memcpy(f + 6, &b[v.vertices + i * Stride + 28], 8);
        memcpy(&positions[i * 3], f, 12);
        memcpy(&attributes[i * 5], f + 3, 12);
        memcpy(&attributes[i * 5 + 3], f + 6, 8);
    }
    std::vector<int> owner(V, -1);
    std::vector<std::vector<unsigned>> input(v.groupCount);
    bool shared = false;
    size_t total = 0;
    for (unsigned g = 0; g < v.groupCount; ++g)
    {
        const uint8_t* e = &b[v.groups + g * GroupBytes];
        const uint32_t count = get32(e + GroupCount), start = get32(e + GroupStart);
        for (uint32_t i = 0; i < count; ++i)
        {
            uint16_t index;
            memcpy(&index, &b[v.indices + 2 * (start + i)], 2);
            input[g].push_back(index);
            shared = shared || (owner[index] >= 0 && owner[index] != int(g));
            owner[index] = int(g);
        }
        total += count;
    }
    if (size_t(target) * 3 >= total)
        return (*why = "already at the target", false);

    const float weights[5] = { NormalWeight, NormalWeight, NormalWeight, UvWeight, UvWeight };
    const unsigned options = meshopt_SimplifyErrorAbsolute | (permissive ? meshopt_SimplifyPermissive : 0u);
    std::vector<std::vector<unsigned>> result(v.groupCount);
    if (!shared)
    {
        std::vector<unsigned> all, dst(total);
        for (const auto& in : input)
            all.insert(all.end(), in.begin(), in.end());
        dst.resize(meshopt_simplifyWithAttributes(dst.data(), all.data(), all.size(), positions.data(), V, 12,
                                                  attributes.data(), 20, weights, 5, nullptr, size_t(target) * 3,
                                                  error, options, nullptr));
        for (size_t t = 0; t < dst.size(); t += 3)
        {
            const int g = owner[dst[t]];
            result[size_t(g)].insert(result[size_t(g)].end(), &dst[t], &dst[t] + 3);
        }
    }
    else
    {
        for (unsigned g = 0; g < v.groupCount; ++g)
        {
            std::vector<unsigned>& dst = result[g];
            dst.resize(input[g].size());
            const size_t want = std::max<size_t>(3, size_t(double(input[g].size()) * target * 3 / double(total)) / 3 * 3);
            dst.resize(meshopt_simplifyWithAttributes(dst.data(), input[g].data(), input[g].size(), positions.data(),
                                                      V, 12, attributes.data(), 20, weights, 5, nullptr, want, error,
                                                      options | meshopt_SimplifyLockBorder, nullptr));
        }
    }

    std::vector<int> remap(V, -1);
    std::vector<unsigned> kept;
    for (auto& r : result)
    {
        if (r.empty())
            continue;
        meshopt_optimizeVertexCache(r.data(), r.data(), r.size(), V);
        for (unsigned i : r)
            remap[i] = 0;
    }
    unsigned verts = 0;
    for (unsigned i = 0; i < V; ++i)
        if (remap[i] == 0)
            remap[i] = int(verts++);
    if (!verts)
        return (*why = "nothing left", false);

    Bytes vertexBytes(size_t(verts) * Stride), groupBytes, indexBytes;
    for (unsigned i = 0; i < V; ++i)
        if (remap[i] >= 0)
            memcpy(&vertexBytes[size_t(remap[i]) * Stride], &b[v.vertices + i * Stride], Stride);
    unsigned groups = 0, tris = 0;
    for (unsigned g = 0; g < v.groupCount; ++g)
    {
        if (result[g].empty())
            continue;
        const size_t at = groupBytes.size();
        groupBytes.insert(groupBytes.end(), &b[v.groups + g * GroupBytes], &b[v.groups + (g + 1) * GroupBytes]);
        put32(&groupBytes[at + GroupCount], uint32_t(result[g].size()));
        put32(&groupBytes[at + GroupStart], uint32_t(indexBytes.size() / 2));
        for (unsigned i : result[g])
        {
            const uint16_t n = uint16_t(remap[i]);
            indexBytes.push_back(uint8_t(n));
            indexBytes.push_back(uint8_t(n >> 8));
        }
        ++groups;
        tris += unsigned(result[g].size() / 3);
    }

    Bytes header(&b[v.meshHeader], &b[v.meshHeaderEnd]);
    put32(&header[MeshGroups], groups);
    put32(&header[MeshTris], tris);
    put32(&header[MeshVerts], verts);
    Bytes o(b.begin(), b.begin() + long(v.meshAt));
    put32(&o[v.header + SolidTris], tris);
    const size_t meshAt = o.size();
    o.resize(meshAt + 8);
    put32(&o[meshAt], Mesh);
    const Bytes* payloads[4] = { &header, &vertexBytes, &groupBytes, &indexBytes };
    const uint32_t ids[4] = { MeshHeader, Vertices, Groups, Indices };
    for (int k : v.order)
        child(&o, ids[k], k == 1 ? 0x80 : 16, payloads[k]->data(), payloads[k]->size());
    put32(&o[meshAt + 4], uint32_t(o.size() - meshAt - 8));
    put32(&o[4], uint32_t(o.size() - 8));
    if (stats)
    {
        stats->trisBefore = unsigned(total / 3);
        stats->trisAfter = tris;
        stats->groupsBefore = v.groupCount;
        stats->groupsAfter = groups;
        stats->vertsBefore = V;
        stats->vertsAfter = verts;
    }
    *out = std::move(o);
    return true;
}

bool lodFile(const std::string& inPath, const std::string& outPath, bool* converted, Report* r, std::string* why,
             const Tick& tick, const Targets& targets, unsigned threads)
{
    *converted = false;
    *r = Report();
    std::unique_ptr<FILE, int (*)(FILE*)> in(fopen(inPath.c_str(), "rb"), fclose);
    if (!in || fseeko(in.get(), 0, SEEK_END) != 0)
        return (*why = "cannot read " + inPath, false);
    const uint64_t fileSize = uint64_t(ftello(in.get()));
    uint8_t h[8];
    if (fileSize < 16 || !readAt(in.get(), 0, h, 8) || get32(h) != SolidList || get32(h + 4) > fileSize - 8)
        return true;
    const uint64_t listEnd = 8 + uint64_t(get32(h + 4));
    uint64_t headerAt = 0;
    uint32_t headerSize = 0;
    for (uint64_t at = 8; at + 8 <= listEnd && !headerAt;)
    {
        if (!readAt(in.get(), at, h, 8) || get32(h + 4) > listEnd - at - 8)
            return true;
        if (get32(h) == ListHeader)
            headerAt = at, headerSize = get32(h + 4);
        at += 8 + uint64_t(get32(h + 4));
    }
    if (!headerAt || headerSize > MaxHeaderBytes)
        return true;
    Bytes head(headerSize);
    if (!readAt(in.get(), headerAt + 8, head.data(), head.size()))
        return (*why = "cannot read " + inPath, false);
    std::vector<Chunk> kids;
    if (!children(head.data(), 0, head.size(), &kids))
        return (*why = "damaged solid list header", false);
    std::vector<Entry> entries;
    for (const Chunk& c : kids)
        if (c.id == OffsetTable)
            for (size_t e = c.body; e + EntryBytes <= c.end; e += EntryBytes)
            {
                Entry n;
                n.at = e;
                n.hash = get32(&head[e]);
                n.offset = get32(&head[e + 4]);
                n.packed = get32(&head[e + 8]);
                n.unpacked = get32(&head[e + 12]);
                n.flags = get32(&head[e + 16]);
                if (uint64_t(n.offset) + n.packed > fileSize)
                    return (*why = "a solid beyond the file", false);
                entries.push_back(n);
            }
    if (entries.empty())
        return true;

    {
        struct Read
        {
            bool solid = false;
            std::string why;
        };
        std::vector<Read> reads(entries.size());
        Workers readers(entries.size(), threads, entries.size(), "carpack_models", [&]() -> Workers::Make {
            std::shared_ptr<FILE> file(fopen(inPath.c_str(), "rb"), [](FILE* f) { if (f) fclose(f); });
            return [&, file](size_t at) {
                Entry& e = entries[at];
                Bytes s;
                if (!file)
                    reads[at].why = "cannot read " + inPath;
                if (!file || !solidOf(file.get(), e, &s, &reads[at].why) || s.size() < 8 || get32(&s[0]) != Solid)
                    return;
                std::vector<Chunk> top;
                if (!children(s.data(), 8, std::min<size_t>(s.size(), 8 + size_t(get32(&s[4]))), &top))
                    return;
                for (const Chunk& c : top)
                    if (c.id == SolidHeader && alignUp(c.body, 16) + NameAt + NameBytes <= c.end)
                    {
                        const size_t p = alignUp(c.body, 16);
                        const char* name = reinterpret_cast<const char*>(&s[p + NameAt]);
                        e.name.assign(name, strnlen(name, NameBytes));
                        e.tris = get32(&s[p + SolidTris]);
                        e.ok = !e.name.empty();
                    }
                reads[at].solid = true;
            };
        });
        for (size_t at = 0; at < entries.size(); ++at)
        {
            readers.wait(at);
            if (!reads[at].why.empty())
                return (*why = reads[at].why, false);
            r->solids += reads[at].solid;
        }
    }

    const std::vector<Family> list = families(entries);
    unsigned kitTotal = 0, kitCopied = 0;
    for (int L = 1; L <= 2; ++L)
    {
        unsigned total = 0, copied = 0;
        for (const Family& f : list)
            if (f.lod[0] >= 0 && f.lod[L] >= 0 && defaultKit(f.stem))
            {
                const unsigned a = entries[size_t(f.lod[0])].tris;
                total += a;
                if (entries[size_t(f.lod[L])].tris >= CopyShare * float(a))
                    copied += a;
            }
        if (total && (!kitTotal || float(copied) / float(total) > float(kitCopied) / float(kitTotal)))
            kitTotal = total, kitCopied = copied;
    }
    r->kitCopied = kitTotal ? float(kitCopied) / float(kitTotal) : 0.0f;
    if (r->kitCopied < KitGate)
        return true;

    struct Job
    {
        size_t entry;
        int lod;
        unsigned target;
    };
    std::vector<Job> jobs;
    for (const Family& f : list)
    {
        if (f.lod[0] < 0 || entries[size_t(f.lod[0])].tris < MinTris)
            continue;
        const unsigned a = entries[size_t(f.lod[0])].tris;
        for (int L = 1; L < 4; ++L)
            if (f.lod[L] >= 0 && entries[size_t(f.lod[L])].tris >= CopyShare * float(a))
                jobs.push_back({ size_t(f.lod[L]), L,
                                 std::max(1u, unsigned(std::lround(double(targets.ratio[L - 1]) * a))) });
    }
    std::sort(jobs.begin(), jobs.end(),
              [&](const Job& x, const Job& y) { return entries[x.entry].offset < entries[y.entry].offset; });

    std::unique_ptr<FILE, int (*)(FILE*)> out(fopen(outPath.c_str(), "w+b"), fclose);
    if (!out || !copyFile(in.get(), fileSize, out.get()))
        return (*why = "cannot write " + outPath, false);
    // A model made by a worker: its new block, or why it is kept.
    struct Made
    {
        Bytes filled;
        uint32_t packed = 0, before = 0, after = 0;
        MeshStats stats;
        bool ok = false;
        std::string kept, why;
    };
    std::vector<Made> made(jobs.size());
    Workers makers(jobs.size(), threads, size_t(std::max(1u, threads)) * 4, "carpack_models", [&]() -> Workers::Make {
        std::shared_ptr<FILE> file(fopen(inPath.c_str(), "rb"), [](FILE* f) { if (f) fclose(f); });
        return [&, file](size_t at) {
            const Job& j = jobs[at];
            const Entry& e = entries[j.entry];
            Made& m = made[at];
            Bytes s, rebuilt, block;
            if (!file)
                m.why = "cannot read " + inPath;
            if (!file || !solidOf(file.get(), e, &s, &m.why) ||
                !simplifySolid(s, j.target, targets.error[j.lod - 1], targets.permissive[j.lod - 1], &rebuilt, &m.stats,
                               &m.kept))
                return;
            if (e.flags & PackedBlock)
                block = bin::jdlz(rebuilt.data(), rebuilt.size());
            else
            {
                const size_t left = e.packed > rebuilt.size() ? e.packed - rebuilt.size() : 0;
                if (left && left < 8)
                {
                    m.kept = "no room for the filler chunk";
                    return;
                }
                block = rebuilt;
                if (left)
                {
                    block.resize(e.packed, 0);
                    put32(&block[rebuilt.size() + 4], uint32_t(left - 8));
                }
            }
            if (block.size() > e.packed)
            {
                m.kept = "larger than its old block";
                return;
            }
            m.packed = (e.flags & PackedBlock) ? uint32_t(block.size()) : uint32_t(rebuilt.size());
            m.before = uint32_t(s.size());
            m.after = uint32_t(rebuilt.size());
            block.resize(e.packed, 0);
            m.filled = std::move(block);
            m.ok = true;
        };
    });
    for (size_t at = 0; at < jobs.size(); ++at)
    {
        if (tick && !tick(unsigned(at), unsigned(jobs.size())))
            return (*why = "cancelled", false);
        makers.wait(at);
        Made& m = made[at];
        const Job& j = jobs[at];
        const Entry& e = entries[j.entry];
        if (!m.why.empty())
            return (*why = m.why, false);
        if (!m.ok)
            keep(r, e.name, m.kept);
        else
        {
            if (!writeAt(out.get(), e.offset, m.filled.data(), m.filled.size()))
                return (*why = "cannot write " + outPath, false);
            put32(&head[e.at + 8], m.packed);
            put32(&head[e.at + 12], m.after);
            ++r->rebuilt;
            r->trisBefore[j.lod - 1] += m.stats.trisBefore;
            r->trisAfter[j.lod - 1] += m.stats.trisAfter;
            r->groupsBefore[j.lod - 1] += m.stats.groupsBefore;
            r->groupsAfter[j.lod - 1] += m.stats.groupsAfter;
            r->solidBytesBefore += m.before;
            r->solidBytesAfter += m.after;
        }
        Bytes().swap(m.filled);
        makers.done(at);
    }
    if (!r->rebuilt)
    {
        out.reset();
        remove(outPath.c_str());
        return true;
    }
    if (!writeAt(out.get(), headerAt + 8, head.data(), head.size()) || fflush(out.get()) != 0)
        return (*why = "cannot write " + outPath, false);
    *converted = true;
    return true;
}

} } }

// Online free roam: the pixels of another player's paint, made on a thread of their own. The game's own paint (0x61D790)
// hands its loops over instead of running them; the textures are written by a later step.
#include "carwork.h"
#include "paintjob.h"
#include "paintwork.h"
#include "roam_host_vita.h"

#include <platform/log.h>
#include <platform/switches.h>
#include <platform/time.h>
#include <winapi/d3d9_native.h>

#include <cstring>
#include <memory>
#include <vector>

namespace bridge = win32::d3d9::bridge;

namespace roam { namespace paint
{

bool g_timed;

namespace
{

// The paint of one ride.
struct Work : work::Job
{
    Work();
    std::unique_ptr<Skin>       skin;
    std::unique_ptr<SkinTables> skinTables;
    std::vector<Rim>            rims;
    std::unique_ptr<RimTables>  rimTables;
    std::vector<bridge::Held*>  sources, targets;
    std::vector<uint32_t>       pixels, sourcePixels;   // of each target and source
    uint32_t                    read = 0, readUs = 0;   // sources read back on the thread
};

void makePaint(work::Job* job)
{
    Work& w = *static_cast<Work*>(job);
    const uint64_t start = pf::ticksUs();
    for (bridge::Held* h : w.sources)
        bridge::readHeld(h);
    w.readUs = uint32_t(pf::ticksUs() - start);
    for (const Rim& r : w.rims)
    {
        prepare(r, *w.rimTables);
        rows(r, *w.rimTables, 0, r.height);
    }
    if (!w.skin)
        return;
    prepare(*w.skin, *w.skinTables);
    for (uint32_t y = 0; y < w.skin->height; y += 16)
        rows(*w.skin, *w.skinTables, y, y + 16 < w.skin->height ? y + 16 : w.skin->height);
    marks(*w.skin);
}

Work::Work() : Job(&makePaint, ROAM_WORK_PAINT) {}

// Game thread only, as all below.
Work* s_work;                   // handed over, or being taken
bool s_taking;
RoamPaintStats s_stats;

uint32_t d3dTexture(uint32_t info)
{
    const uint32_t platform = rc::ld32(info);
    return platform ? rc::ld32(platform + 0x18) : 0;
}

bridge::Held* source(Work& w, uint32_t texture, bool locked, uint32_t bytes)
{
    for (bridge::Held* h : w.sources)
        if (bridge::heldTexture(h) == texture)
            return bridge::heldBytes(h) >= bytes ? h : nullptr;
    bridge::Held* h = locked ? bridge::holdLocked(texture) : bridge::holdPixels(texture, false, bytes);
    if (!h)
        return nullptr;
    w.sources.push_back(h);
    w.sourcePixels.push_back(bytes / 4);
    return h;
}

int checkLevel()
{
    static const int s_level = NFSU_DEV_INT("free_roam_paint_check", 0);
    return s_level;
}

// What the game's lock gives now, against ours.
void check(const bridge::Held* ours, uint32_t n, const char* what)
{
    bridge::Held* theirs = bridge::holdPixels(bridge::heldTexture(ours), false, n * 4);
    if (!theirs)
        return;
    const bool same = !memcmp(bridge::heldPixels(ours), bridge::heldPixels(theirs), n * 4);
    if (same)
        pf::logInfo("[roam] paint check: the %s of %u pixels is the game's", what, n);
    else
        pf::logError("[roam] paint check: the %s of %u pixels differs from the game's", what, n);
    bridge::releaseHeld(theirs, false);
}

void discard(Work* w)
{
    for (size_t i = 0; checking() && i < w->targets.size(); ++i)
        check(w->targets[i], w->pixels[i], "texture");
    for (size_t i = 0; checkLevel() > 1 && i < w->sources.size(); ++i)
        check(w->sources[i], w->sourcePixels[i], "source");
    for (bridge::Held* h : w->sources)
        bridge::releaseHeld(h, false);
    for (bridge::Held* h : w->targets)
        bridge::releaseHeld(h, true);
    delete w;
}

}

bool checking() { return checkLevel() == 1; }

bool taking() { return s_taking; }

void timed(uint32_t us)
{
    ++s_stats.game;
    s_stats.game_us += us;
}

void leave()
{
    if (!s_taking)
        return;
    bridge::setLazyReads(false);
    for (bridge::Held* h : s_work->sources)
    {
        bridge::beginHeldRead(h);
        bridge::readHeld(h);
    }
}

bool takeSkin(uint32_t job)
{
    Work& w = *s_work;
    std::unique_ptr<Skin> s(new Skin());
    LayerPixels from[MaxLayers];
    if (w.skin || !readSkin(job, *s, from))
        return false;
    const uint32_t bytes = s->width * s->height * 4;
    uint32_t textures[MaxLayers][2];
    for (uint32_t i = 0; i < s->layers; ++i)
        for (uint32_t q = 0; q < 2; ++q)
        {
            textures[i][q] = from[i].info[q] ? d3dTexture(from[i].info[q]) : 0;
            if (!bridge::heldLocked(textures[i][q], from[i].bits[q], bytes))
                return false;
        }
    bridge::Held* target = bridge::holdPixels(d3dTexture(rc::ld32(job)), true, bytes);
    if (!target)
        return false;
    w.targets.push_back(target);
    w.pixels.push_back(bytes / 4);
    s->target = static_cast<uint32_t*>(bridge::heldPixels(target));
    for (uint32_t i = 0; i < s->layers; ++i)
        for (uint32_t texture : textures[i])
            source(w, texture, true, bytes);
    w.skinTables.reset(new SkinTables());
    w.skin = std::move(s);
    return true;
}

bool takeRim(uint32_t target, uint32_t from, uint32_t mask, uint32_t colour)
{
    Work& w = *s_work;
    uint32_t width = 0, height = 0;
    const uint32_t pixels = plain(target) ? pixelCount(target, width, height) : 0;
    if (!pixels)
        return false;
    bridge::Held* a = source(w, d3dTexture(from), false, pixels * 4);
    bridge::Held* b = a ? source(w, d3dTexture(mask), false, pixels * 4) : nullptr;
    bridge::Held* t = b ? bridge::holdPixels(d3dTexture(target), true, pixels * 4) : nullptr;
    if (!t)
        return false;
    w.targets.push_back(t);
    w.pixels.push_back(pixels);
    if (!w.rimTables)
        w.rimTables.reset(new RimTables());
    w.rims.push_back({ static_cast<uint32_t*>(bridge::heldPixels(t)), static_cast<const uint32_t*>(bridge::heldPixels(a)),
                       static_cast<const uint32_t*>(bridge::heldPixels(b)), width, height, colour });
    return true;
}

bool finish(bool wait)
{
    if (!s_work || s_taking)
        return true;
    if (!work::ended(s_work))
    {
        if (!wait)
            return false;
        const uint32_t us = work::wait(s_work);
        ++s_stats.waits;
        s_stats.wait_us += us;
        if (us > s_stats.wait_max)
            s_stats.wait_max = us;
    }
    Work* w = s_work;
    s_work = nullptr;
    ++s_stats.paints;
    s_stats.us += w->us();
    s_stats.queued += w->queued();
    s_stats.rims += uint32_t(w->rims.size());
    s_stats.sources += uint32_t(w->sources.size());
    s_stats.read += w->read;
    s_stats.read_us += w->readUs;
    for (uint32_t i = 0; w->skin && i < w->skin->layers; ++i)
    {
        ++s_stats.layers;
        s_stats.tinted += w->skin->layer[i].tint != 0;
    }
    if (w->us() > s_stats.max)
        s_stats.max = w->us();
    discard(w);
    return true;
}

}}

using namespace roam::paint;

extern "C"
{

int roam_vita_paint_on(void)
{
    static const bool s_on = NFSU_DEV_BOOL("free_roam_paint_thread", true);
    return s_on;
}

void roam_vita_paint_begin(void)
{
    finish(true);
    s_work = new Work();
    s_taking = true;
    bridge::setLazyReads(true);
}

int roam_vita_paint_end(void)
{
    s_taking = false;
    bridge::setLazyReads(false);
    if (s_work->targets.empty())
    {
        Work* w = s_work;
        s_work = nullptr;
        discard(w);
        return 0;
    }
    for (bridge::Held* h : s_work->sources)
    {
        s_work->read += bridge::heldUnread(h);
        bridge::beginHeldRead(h);
    }
    roam::work::post(s_work);
    return 1;
}

void roam_vita_paint_timed(int on)
{
    g_timed = on != 0;
}

int roam_vita_paint_busy(void)
{
    return s_work && !roam::work::ended(s_work);
}

void roam_vita_paint_job(RoamJob* j)
{
    roam::work::state(s_taking ? nullptr : s_work, j);
}

int roam_vita_work_running(int* waiting)
{
    return roam::work::running(waiting);
}

void roam_vita_paint_stats(RoamPaintStats* out)
{
    *out = s_stats;
    s_stats = RoamPaintStats();
}

int roam_vita_paint_put(int wait)
{
    return finish(wait != 0);
}

}

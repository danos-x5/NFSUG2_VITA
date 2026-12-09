// Online menu: libpgf on a worker, one font per script group; the game thread only asks and collects.

#include "onlinemenu_font.h"

#ifdef DEV_SETTINGS

#ifdef __vita__
#include <platform/log.h>
#include <platform/sync.h>
#include <platform/time.h>
#include <psp2/pgf.h>
#include <psp2/sysmodule.h>
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <malloc.h>
#endif

namespace ug2 { namespace onlinemenu {

#ifdef __vita__

namespace
{

size_t s_fontBytes = 0;

void* fontAlloc(void*, unsigned int size)
{
    s_fontBytes += size;
    return memalign(8, size);
}

void fontFree(void*, void* p)
{
    free(p);
}

class System : public GlyphSource
{
public:
    bool ready() override { return m_ready.load(std::memory_order_acquire); }
    int ascent() override { return m_ascent; }
    int lineHeight() override { return m_line; }

    void request(uint32_t code) override
    {
        {
            pf::LwLockGuard lock(m_mutex);
            m_wanted.push_back(code);
        }
        m_wake.post();
    }

    void collect(std::vector<GlyphBitmap>* out) override
    {
        pf::LwLockGuard lock(m_mutex);
        for (GlyphBitmap& g : m_drawn)
            out->push_back(std::move(g));
        m_drawn.clear();
    }

    void open()
    {
        if (m_thread)
            return;
        m_thread = new pf::Thread("menu_font", &entry, this, pf::Thread::PriorityLow, 128 * 1024);
        m_thread->start();
    }

private:
    enum Group { Default, Japanese, Korean, Chinese, GroupCount };

    static int entry(void* self)
    {
        static_cast<System*>(self)->run();
        return 0;
    }

    void run()
    {
        openLibrary();
        m_ready.store(true, std::memory_order_release);
        std::vector<uint32_t> wanted;
        for (;;)
        {
            m_wake.wait();
            {
                pf::LwLockGuard lock(m_mutex);
                wanted.swap(m_wanted);
            }
            for (uint32_t code : wanted)
            {
                GlyphBitmap g = {};
                if (!m_fonts[Default])
                    bundledGlyph(code, &g);
                else
                    draw(code, &g);
                g.code = code;
                pf::LwLockGuard lock(m_mutex);
                m_drawn.push_back(std::move(g));
            }
            wanted.clear();
        }
    }

    void openLibrary()
    {
        const uint64_t start = pf::ticksUs();
        m_ascent = bundledAscent();
        m_line = bundledLineHeight();
        if (sceSysmoduleLoadModule(SCE_SYSMODULE_PGF) >= 0)
        {
            SceFontNewLibParams params;
            memset(&params, 0, sizeof(params));
            params.numFonts = GroupCount;
            params.allocFunc = &fontAlloc;
            params.freeFunc = &fontFree;
            unsigned int error = 1;
            m_lib = sceFontNewLib(&params, &error);
            if (error != 0)
                m_lib = nullptr;
        }
        if (m_lib && openGroup(Default))
        {
            int line = 0, ascent = 0;
            SceFontInfo info;
            memset(&info, 0, sizeof(info));
            if (sceFontGetFontInfo(m_fonts[Default], &info) >= 0)
                line = int(info.maxGlyphHeight) + 2;
            SceFontCharInfo h;
            if (sceFontGetCharInfo(m_fonts[Default], 'H', &h) >= 0)
                ascent = int(h.bitmapTop) + 2;
            m_ascent = ascent > 8 && ascent < 40 ? ascent : 18;
            m_line = line >= m_ascent + 4 && line <= 48 ? line : m_ascent + 8;
        }
        pf::logInfo("online menu: system font %s in %u ms, %u KB, line %d px, ascent %d px",
                    m_fonts[Default] ? "opened" : "missing", unsigned((pf::ticksUs() - start) / 1000),
                    unsigned(s_fontBytes / 1024), m_line, m_ascent);
    }

    bool openGroup(Group group)
    {
        if (m_tried[group])
            return m_fonts[group] != nullptr;
        m_tried[group] = true;
        static const unsigned Languages[GroupCount] = { SCE_FONT_LANGUAGE_DEFAULT, SCE_FONT_LANGUAGE_JAPANESE,
                                                        SCE_FONT_LANGUAGE_KOREAN, SCE_FONT_LANGUAGE_CJK };
        SceFontStyle style;
        memset(&style, 0, sizeof(style));
        style.fontLanguage = SceFontLanguageCode(Languages[group]);
        unsigned int error = 1;
        const int index = sceFontFindOptimumFont(m_lib, &style, &error);
        if (error != 0 || index < 0)
            return false;
        error = 1;
        m_fonts[group] = sceFontOpen(m_lib, index, 0, &error);
        if (error != 0)
            m_fonts[group] = nullptr;
        pf::logInfo("online menu: font group %d %s, fonts hold %u KB", int(group),
                    m_fonts[group] ? "opened" : "missing", unsigned(s_fontBytes / 1024));
        return m_fonts[group] != nullptr;
    }

    static Group groupOf(uint32_t code)
    {
        if ((code >= 0x1100 && code < 0x1200) || (code >= 0x3130 && code < 0x3190) || (code >= 0xac00 && code < 0xd7b0))
            return Korean;
        if ((code >= 0x2e80 && code < 0x3130) || (code >= 0xff00 && code < 0xfff0))
            return Japanese;
        if (code >= 0x3400 && code < 0xa000)
            return Chinese;
        return Default;
    }

    void draw(uint32_t code, GlyphBitmap* out)
    {
        if (code > 0xffff)
            return;
        const Group group = groupOf(code);
        const SceFontHandle font = openGroup(group) ? m_fonts[group] : m_fonts[Default];
        SceFontCharInfo info;
        if (sceFontGetCharInfo(font, code, &info) < 0 || info.bitmapWidth > 64 || info.bitmapHeight > 64)
            return;
        const int w = int(info.bitmapWidth), h = int(info.bitmapHeight), pitch = (w + 3) & ~3;
        std::vector<uint8_t> pixels(size_t(pitch) * h + 1);
        if (w && h)
        {
            SceFontGlyphImage image;
            memset(&image, 0, sizeof(image));
            image.pixelFormat = SCE_FONT_PIXELFORMAT_8;
            image.bufWidth = uint16_t(pitch);
            image.bufHeight = uint16_t(h);
            image.bytesPerLine = uint16_t(pitch);
            image.bufferPtr = reinterpret_cast<unsigned int>(pixels.data());
            if (sceFontGetCharGlyphImage(font, code, &image) < 0)
                return;
        }
        out->alpha.resize(size_t(w) * h);
        for (int y = 0; y < h; ++y)
            memcpy(out->alpha.data() + size_t(y) * w, pixels.data() + size_t(y) * pitch, size_t(w));
        out->width = w;
        out->height = h;
        out->left = int(info.bitmapLeft);
        out->top = int(info.bitmapTop);
        out->advance64 = int(info.sfp26AdvanceH);
        out->ok = true;
    }

    pf::LwMutex m_mutex{"menu_font"};           // guards m_wanted and m_drawn
    pf::Semaphore m_wake{"menu_font", 0};
    std::atomic<bool> m_ready{false};
    std::vector<uint32_t> m_wanted;
    std::vector<GlyphBitmap> m_drawn;
    pf::Thread* m_thread = nullptr;
    int m_ascent = 0, m_line = 0;
    SceFontLibHandle m_lib = nullptr;           // worker, as the rest
    SceFontHandle m_fonts[GroupCount] = {};
    bool m_tried[GroupCount] = {};
};

System& fonts()
{
    static System s_font;
    return s_font;
}

}

GlyphSource& systemFont()
{
    return fonts();
}

void openSystemFont()
{
    fonts().open();
}

#else

GlyphSource& systemFont()
{
    return bundledFont();
}

void openSystemFont()
{
}

#endif

}}

#endif

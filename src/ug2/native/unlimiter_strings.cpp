// NFSU2 Unlimiter's language strings merged into the loaded language table; see unlimiter_strings.h.

#include "unlimiter_strings.h"

#include "../language.h"

#include <platform/log.h>
#include <recomp.h>

#include <algorithm>
#include <cstring>

namespace ug2 { namespace unlimiter { namespace strings {

namespace
{
const int Languages = 8;    // ENGLISH .. DANISH; the mod has no Korean, Chinese or Japanese file
const char* const Names[Languages] = { "ENGLISH", "FRENCH", "GERMAN", "ITALIAN", "SPANISH", "DUTCH", "SWEDISH", "DANISH" };

// The mod's file for a language index; Korean, Chinese, Japanese: English.
int fileOf(int languageIndex)
{
    return languageIndex >= Languages && languageIndex < language::Count ? 0 : languageIndex;    // deviation 7
}
}

// NFSU2 Unlimiter 3.1.1.1337: generated from NFSU2 Unlimiter 3.1.1.1337's Binary\Strings\<language>.end (UTF-8 to the game's Latin-1).
const char* const Keys[Count] = {
    "VISUAL_PART_FRONT_FENDER",
    "VISUAL_PART_REAR_QUARTER",
    "VISUAL_PART_ROOF",
    "VISUAL_PART_TRUNK",
    "VISUAL_PART_CABIN",
    "PAINT_AUDIO",
    "CUSTOMIZE_CANT_PAINT_STOCK_TRUNK",
    "UI_ICE_LICENSE_PLATES",
    "UI_ICE_NEON_CABIN_LAYOUT",
    "STYLE00_CABIN_NEON",
    "STYLE01_CABIN_NEON",
    "STYLE02_CABIN_NEON",
    "STYLE03_CABIN_NEON",
    "VISUAL_PART_ATTACHMENT1",
    "VISUAL_PART_ATTACHMENT2",
    "VISUAL_PART_ATTACHMENT3",
    "VISUAL_PART_ATTACHMENT4",
    "VISUAL_PART_ATTACHMENT5",
    "RIMS_BRAND_CUSTOM",
    "RIMS_BRAND_ADVAN",
};
namespace
{

const char* const Texts[Languages][Count] = {
    { // ENGLISH
        "Fenders",
        "Quarter Panels",
        "Roofs",
        "Trunks",
        "Interior",
        "Trunk Audio",
        "You must upgrade your trunk to CUSTOM LAYOUT before you can choose trunk audio colors.",
        "License Plates",
        "Cabin Neon Layout",
        "STOCK",
        "STANDARD LAYOUT",
        "TUNED LAYOUT",
        "CUSTOM LAYOUT",
        "Attachment 1",
        "Attachment 2",
        "Attachment 3",
        "Attachment 4",
        "Attachment 5",
        "Custom",
        "Advan",
    },
    { // FRENCH
        "Garde-boue",
        "Quart de Panneaux",
        "Toits",
        "Tronc",
        "Int\xE9""rieure",
        "Audio Coffre",
        "Vous devez mettre \xE0"" niveau votre tronc vers DECO PERSONNALISEE avant de pouvoir choisir les couleurs audio du tronc.",
        "Plaques d'immatriculation",
        "Disposition N\xE9""on pour habitacle",
        "SERIE",
        "DECO STANDARD",
        "DECO TUNEE",
        "DECO PERSONNALISEE",
        "Pi\xE8""ce de Fixation 1",
        "Pi\xE8""ce de Fixation 2",
        "Pi\xE8""ce de Fixation 3",
        "Pi\xE8""ce de Fixation 4",
        "Pi\xE8""ce de Fixation 5",
        "Personnalis\xE9""",
        "Advan",
    },
    { // GERMAN
        "Kotfl\xFC""gel",
        "Viertelpaneele",
        "D\xE4""cher",
        "Kofferraum",
        "Innere",
        "Kofferraum-Audiofarben",
        "Sie m\xFC""ssen Ihren Trunk auf STUFE 3 aktualisieren, bevor Sie die Kofferraum-Audiofarben ausw\xE4""hlen k\xF6""nnen.",
        "Nummernschilder",
        "Innenraum-Neon-Layout",
        "SERIE",
        "STUFE 1",
        "STUFE 2",
        "STUFE 3",
        "Anhang 1",
        "Anhang 2",
        "Anhang 3",
        "Anhang 4",
        "Anhang 5",
        "Benutzerdefiniert",
        "Advan",
    },
    { // ITALIAN
        "Parafanghi",
        "Pannelli Quarti",
        "Tetti",
        "Tronco",
        "Interni",
        "Audio baule",
        "Devi aggiornare il tuo bagagliaio a LAYOUT PERSONALIZZATO prima di poter scegliere i colori audio del bagagliaio.",
        "Targhe",
        "Disposizione al Neon abitacolo",
        "DI SERIE",
        "LAYOUT STANDARD",
        "LAYOUT MODIFICATO",
        "LAYOUT PERSONALIZZATO",
        "Attaccamento 1",
        "Attaccamento 2",
        "Attaccamento 3",
        "Attaccamento 4",
        "Attaccamento 5",
        "Personalizzato",
        "Advan",
    },
    { // SPANISH
        "Guardabarros",
        "Paneles Cuartos",
        "Techo",
        "Maletero",
        "Interno",
        "Sonido en maletero",
        "Debe actualizar su maletero a DISE\xD1""O PERSONALIZADO antes de poder elegir los colores de audio del maletero.",
        "Matr\xED""culas",
        "Dise\xF1""o de Ne\xF3""n en cabina",
        "DE SERIE",
        "DISE\xD1""O NORMAL",
        "DISE\xD1""O MODIFICADO",
        "DISE\xD1""O PERSONALIZADO",
        "Accesorio 1",
        "Accesorio 2",
        "Accesorio 3",
        "Accesorio 4",
        "Accesorio 5",
        "Personalizado",
        "Advan",
    },
    { // DUTCH
        "Spatborden",
        "Kwartpanelen",
        "Dak",
        "Kofferbak",
        "Interieur",
        "Kofferbak Audio",
        "U moet uw trunk upgraden naar AANPASBARE LAYOUT voordat u trunk-audiokleuren kunt kiezen.",
        "Kenteken Plaat",
        "Cabine Neon Lay-out",
        "STANDAARD",
        "STANDAARD LAYOUT",
        "GETUNEDE LAYOUT",
        "AANPASBARE LAYOUT",
        "Bevestigingsdeel 1",
        "Bevestigingsdeel 2",
        "Bevestigingsdeel 3",
        "Bevestigingsdeel 4",
        "Bevestigingsdeel 5",
        "Speciaal",
        "Advan",
    },
    { // SWEDISH
        "Sk\xE4""rmar",
        "Kvartalspaneler",
        "Tak",
        "Bagageutrymme",
        "Interi\xF6""r",
        "Ljud i bagageutrymmet",
        "Du m\xE5""ste uppgradera din bagageutrymme till EGEN LAYOUT innan du kan v\xE4""lja bagagerums ljudf\xE4""rger.",
        "Registreringsskyltar",
        "Layout av Neon i kup\xE9""n",
        "STANDARD",
        "STANDARDLAYOUT",
        "ANPASSAD LAYOUT",
        "EGEN LAYOUT",
        "F\xE4""ste 1",
        "F\xE4""ste 2",
        "F\xE4""ste 3",
        "F\xE4""ste 4",
        "F\xE4""ste 5",
        "Anpassad",
        "Advan",
    },
    { // DANISH
        "Sk\xE6""rme",
        "Kvartalspaneler",
        "Tag",
        "Bagagerum",
        "Interi\xF8""r",
        "Lydanl\xE6""g i bagagerum",
        "Du skal opgradere din bagagerum til SPECIALBYGGET LAYOUT, f\xF8""r du kan v\xE6""lge bagagerumslydfarver.",
        "Nummerplader",
        "Kabineneon Layout",
        "FABRIK",
        "STANDARDLAYOUT",
        "TUNET LAYOUT",
        "SPECIALBYGGET LAYOUT",
        "Vedh\xE6""ftning 1",
        "Vedh\xE6""ftning 2",
        "Vedh\xE6""ftning 3",
        "Vedh\xE6""ftning 4",
        "Vedh\xE6""ftning 5",
        "Brugerdefinerede",
        "Advan",
    },
};

using x86::reg32;

const reg32 TableEntries = 0x8383d8, TableCount = 0x8383d0;

uint32_t hashOf(const char* text)
{
    uint32_t h = 0xffffffff;
    for (; *text; ++text)
        h = h * 33 + uint8_t(*text);
    return h;
}

}

std::vector<std::string> texts(int languageIndex)
{
    std::vector<std::string> out;
    const int file = fileOf(languageIndex);
    if (file < 0 || file >= Languages)
        return out;
    for (int i = 0; i < Count; ++i)
        out.push_back(Texts[file][i]);
    return out;
}

std::vector<Entry> merge(const std::vector<Entry>& table, const std::vector<Entry>& added)
{
    std::vector<Entry> out(table);
    for (const Entry& a : added)
    {
        const auto at = std::find_if(out.begin(), out.end(), [&](const Entry& e) { return e.hash == a.hash; });
        if (at != out.end())
            at->text = a.text;
        else
            out.push_back(a);
    }
    std::stable_sort(out.begin(), out.end(), [](const Entry& a, const Entry& b) { return a.hash < b.hash; });
    return out;
}

reg32 blockBytes(reg32 entries)
{
    size_t textBytes = 0;
    for (int l = 0; l < Languages; ++l)
    {
        size_t n = 0;
        for (int i = 0; i < Count; ++i)
            n += strlen(Texts[l][i]) + 1;
        textBytes = std::max(textBytes, n);
    }
    return reg32(8 * (entries + Count) + textBytes);
}

int mergeInto(reg32 block, reg32 capacity, int language)
{
    const std::vector<std::string> add = texts(language);
    const reg32 table = rc::ld32(TableEntries), count = rc::ld32(TableCount);
    if (add.empty() || !table || capacity < blockBytes(count))
        return 0;
    std::vector<Entry> entries(count);
    for (reg32 i = 0; i < count; ++i)
        entries[i] = { rc::ld32(table + 8 * i), rc::ld32(table + 8 * i + 4) };
    reg32 at = block + 8 * (count + Count);
    std::vector<Entry> added;
    for (int i = 0; i < Count; ++i)
    {
        const std::string& t = add[size_t(i)];
        for (size_t c = 0; c <= t.size(); ++c)
            rc::st8(at + reg32(c), c < t.size() ? uint8_t(t[c]) : 0);
        added.push_back({ hashOf(Keys[i]), at });
        at += reg32(t.size() + 1);
    }
    const std::vector<Entry> merged = merge(entries, added);
    for (size_t i = 0; i < merged.size(); ++i)
    {
        rc::st32(block + reg32(8 * i), merged[i].hash);
        rc::st32(block + reg32(8 * i + 4), merged[i].text);
    }
    rc::st32(TableEntries, block);
    rc::st32(TableCount, reg32(merged.size()));
    pf::logInfo("unlimiter: %d strings of the mod's %s file in the language table (%u entries, %u before)", Count,
                Names[fileOf(language)], unsigned(merged.size()), unsigned(count));
    return Count;
}

}}}

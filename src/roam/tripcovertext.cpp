// The cover's lines: the Revived fork's mp_cover (MIT) with th0mk's card texts (nfsu2-web 9e02302, MIT,
// LICENSE.nfsu2-web, web/src/app/lang/*.json). English for Korean, Chinese and Japanese.

#include "tripcovertext.h"

#include <cstdio>
#include <cstring>

namespace roam { namespace tripcover {

namespace
{

enum Text
{
    StepLeaving, StepSetting, StepLooking, StepWaiting, StepStarting, StepLoadingRace, StepNextHeat, StepBack, StepLoading,
    KindRace, KindUrl, KindCircuit, KindSprint, KindStreetX, KindDrag, KindDrift,
    Results, FinalStandings, HeatResults, Standings, HeatOf, Stage, Host, You, Dnf, CareerWin, FriendWin,
    Heat1, Heats, Lap1, Laps, Point1, Points,
    TextCount
};

const int StepCount = StepLoading + 1, KindCount = KindDrift - KindRace + 1;

struct Language
{
    const char* name;
    const char* text[TextCount];
};

const Language Languages[] = {
    { "english",
      { "Leaving free roam", "Setting up the race", "Looking for the host's race", "Waiting for the others", "Starting the race", "Loading the race", "Getting the next heat ready", "Back to free roam", "Loading", "race", "URL race", "circuit", "sprint", "Street X", "drag", "drift", "Results", "Final standings", "Heat {k} results", "Standings", "Heat {k} of {n}", "Stage {n}", "host", "You", "DNF", "Career win", "Friend's win", "{n} heat", "{n} heats", "{n} lap", "{n} laps", "{n} point", "{n} points" } },
    { "french",
      { "Sortie du mode Exploration", "Préparation de la course", "Recherche de la course de l'hôte", "En attente des autres", "Lancement de la course", "Chargement de la course", "Préparation de la manche suivante", "Retour au mode Exploration", "Chargement", "Course", "Course CCU", "Circuit", "Sprint", "Street X", "Drag", "Drift", "Résultats", "Classement final", "Résultats de la manche {k}", "Classement", "Manche {k} sur {n}", "Étape {n}", "hôte", "Vous", "Abandon", "Victoire en carrière", "Victoire d'un ami", "{n} manche", "{n} manches", "{n} tour", "{n} tours", "{n} point", "{n} points" } },
    { "german",
      { "Freie Fahrt wird verlassen", "Rennen wird eingerichtet", "Rennen des Hosts wird gesucht", "Warten auf die anderen", "Rennen wird gestartet", "Rennen wird geladen", "Nächster Lauf wird vorbereitet", "Zurück zur freien Fahrt", "Wird geladen", "Rennen", "URL-Rennen", "Rundkurs", "Sprint", "Street X", "Drag", "Drift", "Ergebnisse", "Endstand", "Ergebnisse Lauf {k}", "Zwischenstand", "Lauf {k} von {n}", "Stufe {n}", "Host", "Du", "Nicht im Ziel", "Karrieresieg", "Sieg eines Freundes", "{n} Lauf", "{n} Läufe", "{n} Runde", "{n} Runden", "{n} Punkt", "{n} Punkte" } },
    { "italian",
      { "Uscita dalla modalità Esplora", "Preparazione della gara", "Ricerca della gara dell'host", "In attesa degli altri", "Avvio della gara", "Caricamento della gara", "Preparazione della prossima manche", "Ritorno alla modalità Esplora", "Caricamento", "Gara", "Gara URL", "Circuito", "Sprint", "Street X", "Sparo", "Dérapage", "Risultati", "Classifica finale", "Risultati della manche {k}", "Classifica", "Manche {k} di {n}", "Livello {n}", "host", "Tu", "Non arrivato", "Vittoria in carriera", "Vittoria di un amico", "{n} manche", "{n} manche", "{n} giro", "{n} giri", "{n} punto", "{n} punti" } },
    { "spanish",
      { "Saliendo de la circulación libre", "Preparando la carrera", "Buscando la carrera del anfitrión", "Esperando a los demás", "Iniciando la carrera", "Cargando la carrera", "Preparando la siguiente manga", "Volviendo a la circulación libre", "Cargando", "Carrera", "Carrera URL", "Circuito", "Sprint", "Calle X", "Aceleración", "Derrape", "Resultados", "Clasificación final", "Resultados de la manga {k}", "Clasificación", "Manga {k} de {n}", "Etapa {n}", "anfitrión", "Tú", "No terminó", "Victoria de carrera", "Victoria de un amigo", "{n} manga", "{n} mangas", "{n} vuelta", "{n} vueltas", "{n} punto", "{n} puntos" } },
    { "portuguese",
      { "Saindo do modo livre", "Preparando a corrida", "Procurando a corrida do anfitrião", "Esperando os outros", "Iniciando a corrida", "Carregando a corrida", "Preparando a próxima bateria", "Voltando ao modo livre", "Carregando", "Corrida", "Corrida URL", "Circuito", "Sprint", "Street X", "Drag", "Drift", "Resultados", "Classificação final", "Resultados da bateria {k}", "Classificação", "Bateria {k} de {n}", "Etapa {n}", "anfitrião", "Você", "Não terminou", "Vitória na carreira", "Vitória de um amigo", "{n} bateria", "{n} baterias", "{n} volta", "{n} voltas", "{n} ponto", "{n} pontos" } },
    { "dutch",
      { "Verkennen verlaten", "Race voorbereiden", "Race van de host zoeken", "Wachten op de anderen", "Race starten", "Race laden", "Volgende heat wordt klaargezet", "Terug naar Verkennen", "Laden", "race", "URL-race", "circuitrace", "sprintrace", "Street X-race", "dragrace", "driftrace", "Uitslag", "Eindstand", "Uitslag heat {k}", "Tussenstand", "Heat {k} van {n}", "Niveau {n}", "host", "Jij", "Niet gefinisht", "Carrièrewinst", "Winst van een vriend", "{n} heat", "{n} heats", "{n} ronde", "{n} ronden", "{n} punt", "{n} punten" } },
    { "swedish",
      { "Lämnar läget Utforska", "Förbereder racet", "Letar efter värdens race", "Väntar på de andra", "Startar racet", "Laddar racet", "Nästa heat förbereds", "Tillbaka till läget Utforska", "Laddar", "race", "URL-race", "banrace", "sprintrace", "Street X-race", "dragrace", "driftrace", "Resultat", "Slutställning", "Resultat heat {k}", "Ställning", "Heat {k} av {n}", "Nivå {n}", "värd", "Du", "Gick ej i mål", "Karriärseger", "En väns seger", "{n} heat", "{n} heat", "{n} varv", "{n} varv", "{n} poäng", "{n} poäng" } },
    { "danish",
      { "Forlader udforsknings-mode", "Gør løbet klar", "Leder efter værtens løb", "Venter på de andre", "Starter løbet", "Indlæser løbet", "Næste heat gøres klar", "Tilbage til udforsknings-mode", "Indlæser", "løb", "URL-løb", "Circuit-løb", "Sprint-løb", "Street X-løb", "Drag-løb", "Drift-løb", "Resultater", "Slutstilling", "Resultater heat {k}", "Stilling", "Heat {k} af {n}", "Niveau {n}", "vært", "Dig", "Ikke i mål", "Karrieresejr", "En vens sejr", "{n} heat", "{n} heats", "{n} omgang", "{n} omgange", "{n} point", "{n} point" } },
    { "polish",
      { "Opuszczanie wolnej jazdy", "Przygotowanie wyścigu", "Szukanie wyścigu gospodarza", "Oczekiwanie na pozostałych", "Start wyścigu", "Wczytywanie wyścigu", "Przygotowanie następnego biegu", "Powrót do wolnej jazdy", "Wczytywanie", "Wyścig", "Wyścig URL", "Okrążenia", "Sprint", "Street X", "Drag", "Drift", "Wyniki", "Klasyfikacja końcowa", "Wyniki biegu {k}", "Klasyfikacja", "Bieg {k} z {n}", "Etap {n}", "gospodarz", "Ty", "Nie ukończył", "Zwycięstwo w karierze", "Zwycięstwo znajomego", "Biegi: {n}", "Biegi: {n}", "Okrążenia: {n}", "Okrążenia: {n}", "Punkty: {n}", "Punkty: {n}" } },
    { "turkish",
      { "Serbest sürüşten çıkılıyor", "Yarış hazırlanıyor", "Kuranın yarışı aranıyor", "Diğerleri bekleniyor", "Yarış başlatılıyor", "Yarış yükleniyor", "Sonraki etap hazırlanıyor", "Serbest sürüşe dönülüyor", "Yükleniyor", "Yarış", "URL yarışı", "Pist", "Sprint", "Street X", "Drag", "Drift", "Sonuçlar", "Final sıralaması", "Etap {k} sonuçları", "Sıralama", "Etap {k}/{n}", "Aşama {n}", "kuran", "Sen", "Bitiremedi", "Kariyer galibiyeti", "Arkadaş galibiyeti", "{n} etap", "{n} etap", "{n} tur", "{n} tur", "{n} puan", "{n} puan" } },
    { "hungarian",
      { "Szabad mód elhagyása", "A verseny előkészítése", "A házigazda versenyének keresése", "Várakozás a többiekre", "A verseny indítása", "A verseny betöltése", "A következő futam előkészítése", "Vissza a szabad módba", "Betöltés", "Verseny", "URL-verseny", "Kör", "Sprint", "Street X", "Drag", "Drift", "Eredmények", "Végeredmény", "{k}. futam eredményei", "Állás", "{k}/{n}. futam", "{n}. szakasz", "házigazda", "Te", "Nem ért célba", "Karriergyőzelem", "Barát győzelme", "{n} futam", "{n} futam", "{n} kör", "{n} kör", "{n} pont", "{n} pont" } },
    { "czech",
      { "Opouštění volné jízdy", "Příprava závodu", "Hledání závodu pořadatele", "Čeká se na ostatní", "Start závodu", "Načítání závodu", "Příprava další jízdy", "Návrat do volné jízdy", "Načítání", "Závod", "Závod URL", "Okruh", "Sprint", "Street X", "Drag", "Drift", "Výsledky", "Konečné pořadí", "Výsledky jízdy {k}", "Pořadí", "Jízda {k} z {n}", "Etapa {n}", "pořadatel", "Ty", "Nedokončil", "Výhra v kariéře", "Výhra přítele", "Jízdy: {n}", "Jízdy: {n}", "Kola: {n}", "Kola: {n}", "Body: {n}", "Body: {n}" } },
    { "slovak",
      { "Opúšťa sa voľná jazda", "Pripravujú sa preteky", "Hľadajú sa preteky organizátora", "Čaká sa na ostatných", "Štartujú sa preteky", "Načítavajú sa preteky", "Pripravuje sa ďalšia jazda", "Návrat do voľnej jazdy", "Načítava sa", "Preteky", "Preteky URL", "Okruh", "Šprint", "Street X", "Drag", "Drift", "Výsledky", "Konečné poradie", "Výsledky jazdy {k}", "Poradie", "Jazda {k} z {n}", "Etapa {n}", "organizátor", "Ty", "Nedokončil", "Výhra v kariére", "Výhra priateľa", "Jazdy: {n}", "Jazdy: {n}", "Kolá: {n}", "Kolá: {n}", "Body: {n}", "Body: {n}" } },
};

const int LanguageCount = int(sizeof(Languages) / sizeof(Languages[0]));

std::string fill(const char* format, int n, int k)
{
    std::string out;
    for (const char* p = format; *p; ++p)
    {
        if (p[0] == '{' && (p[1] == 'n' || p[1] == 'k') && p[2] == '}')
        {
            out += std::to_string(p[1] == 'n' ? n : k);
            p += 2;
        }
        else
            out += *p;
    }
    return out;
}

std::string counted(const Language& l, Text one, int n)
{
    const bool single = n == 1 || (n == 0 && !strcmp(l.name, "french"));
    return fill(l.text[single ? one : one + 1], n, 0);
}

std::string ofEnglish(const Language& l, const char* english, int first, int count, const char* fallback)
{
    for (int i = first; english && i < first + count; ++i)
        if (!strcmp(english, Languages[0].text[i]))
            return l.text[i];
    return english && *english ? english : fallback;
}

std::string raceTime(float seconds)
{
    char t[24];
    const int minutes = int(seconds / 60.0f);
    snprintf(t, sizeof t, "%d:%05.2f", minutes, double(seconds - 60.0f * float(minutes)));
    return t;
}

std::string join(const std::string& a, const std::string& b)
{
    return a.empty() ? b : b.empty() ? a : a + " - " + b;
}

// A name without the line format's tab and newline.
std::string plain(const char* name)
{
    std::string out = name && *name ? name : "?";
    for (char& c : out)
        if (c == '\t' || c == '\n' || c == '\r')
            c = ' ';
    return out;
}

}

int languageOf(const char* name)
{
    for (int i = 0; name && i < LanguageCount; ++i)
        if (!strcmp(name, Languages[i].name))
            return i;
    return 0;
}

std::string lines(const TripCoverState& s, int language)
{
    const Language& l = Languages[language >= 0 && language < LanguageCount ? language : 0];
    std::string title = ofEnglish(l, s.kind, KindRace, KindCount, Languages[0].text[KindRace]);
    if (!title.empty() && title[0] >= 'a' && title[0] <= 'z')
        title[0] = char(title[0] - 32);
    std::string out = "#" + title + "\n";
    std::string where = s.stage ? fill(l.text[Stage], s.stage, 0) : "";
    if (s.heats > 1)
        where = join(where, s.heat ? fill(l.text[HeatOf], s.heats, s.heat) : counted(l, Heat1, s.heats));
    where = join(where, s.track);
    if (s.laps)
        where = join(where, counted(l, Lap1, s.laps));
    if (!where.empty())
        out += "~" + where + "\n";
    out += "-\n";
    if (s.nres)
    {
        out += std::string(" ") + (s.heats < 2 || !s.heat ? l.text[Results] : s.fin ? l.text[FinalStandings]
                                   : fill(l.text[HeatResults], 0, s.heat > 1 ? s.heat - 1 : 1)) + "\n";
        int place = 0;
        for (int i = 0; i < s.nres && i < TC_PLAYERS; ++i)
        {
            const TcResult& r = s.res[i];
            std::string what = !r.finished ? l.text[Dnf] : r.points > 0 ? counted(l, Point1, r.points) : r.time > 0.0f ? raceTime(r.time) : "";
            if (r.ours && s.credit && s.credited != -1)
                what = join(what, l.text[s.credit == 2 ? FriendWin : CareerWin]);
            else if (r.ours && s.prize > 0)
                what += "   +$" + std::to_string(s.prize);
            out += std::string(1, r.ours ? '*' : ' ') + (r.finished ? std::to_string(++place) : "-") + "  " + plain(r.name) + "\t" + what + "\n";
        }
    }
    else
        for (int i = 0; i < s.nplayers && i < TC_PLAYERS; ++i)
        {
            const char look = i == s.me ? '*' : (s.friends | s.crew) >> i & 1u ? '!' : ' ';
            const std::string right = i == 0 ? std::string("(") + l.text[Host] + ")" : i == s.me ? l.text[You] : "";
            out += look + plain(s.names[i]) + (right.empty() ? "" : "\t" + right) + "\n";
        }
    if (s.nstand && !s.fin)
    {
        out += std::string("-\n ") + l.text[Standings] + "\n";
        for (int i = 0; i < s.nstand && i < TC_PLAYERS; ++i)
            out += std::string(1, s.stand[i].ours ? '*' : ' ') + std::to_string(i + 1) + "  " + plain(s.stand[i].name) + "\t"
                 + counted(l, Point1, s.stand[i].points) + "\n";
    }
    return out + "-\n>" + ofEnglish(l, s.step, StepLeaving, StepCount, l.text[StepLoading]) + "...\n";
}

}}

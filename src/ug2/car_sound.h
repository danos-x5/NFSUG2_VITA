#ifndef UG2_CAR_SOUND_H_
#define UG2_CAR_SOUND_H_

// NFSU2 Car Sound Tuner, always on: the seven car sound tables as 100-entry guest copies filled from
// scripts/CarSoundData, and the car type to sound mapping from its per-car files (docs/car-sound-tuner.md).

#include "../mods/car_sound_tuner/car_sound_tuner.h"
#include <x86.h>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace ug2 { namespace carsound {

// One table field: its ini key, kind ('s' string pointer, 'i' int, 'f' float), the mod's older key name.
struct Field
{
    const char* key;            // CarDataMapping: "<Package>.<Key>"
    char kind;
    const char* oldKey;
    bool id;                    // an index, checked against 0..99
};

struct Table
{
    const char* folder;         // under scripts/CarSoundData
    const char* section;        // null: CarDataMapping's package sections
    uint32_t address;           // the stock table in .data
    uint32_t sizeInt;           // the stock table's byte size
    uint32_t entry;
    std::vector<Field> fields;
    bool redirected;            // false: AccelFromIdle, whose references the mod never moves
};

enum TableId { EngineData, DualGinsu, CarDataMapping, ShiftPatterns, SweetnerDataSet, AccelFromIdle, TurboDataSet,
               TableCount };
const std::vector<Table>& tables();

// The value switches (MOD_SWITCHES) and what each holds: a table's address plus a column, or the byte 0x63.
struct Site
{
    uint32_t address;
    int table;                  // TableCount: a limit
    uint32_t column;            // added to the copy's address
    int bytes;                  // 1 or 4
};
const std::vector<Site>& sites();
const uint8_t Limit = 0x63;     // the mod's id limit 99 for CarID and the sweetner id

// Name pool for strings the files give.
const uint32_t PoolBytes = 16384;
uint32_t blockBytes();

// The mod's ini rules: comments cut, first key wins.
typedef std::map<std::string, std::map<std::string, std::string>> Ini;
Ini parseIni(const std::string& text);
bool readIni(const std::string& path, Ini* ini);
// std::stoi, base 16 after 0x; else fallback.
int parseInt(const std::string& text, int fallback);
// atof: 0 when nothing parses.
float parseFloat(const std::string& text);
// One quote off each end.
std::string parseString(const std::string& text);

// The generated code's switch flag (MOD_SWITCHES); always true.
extern bool on;

// Builds the tables and moves the switches when files exist.
int configure(const std::string& gameFolder, x86::reg32 block);
// True when the tables were moved (some CarSoundData file exists).
bool moved();
x86::reg32 tableAddress(int table);

// A car's mapping from its CarTypeMapping file, else gameValue.
int mapping(int carType, const std::string& carName, int gameValue);

}}

#endif

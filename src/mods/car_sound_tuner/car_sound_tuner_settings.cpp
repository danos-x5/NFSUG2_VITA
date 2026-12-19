// NFSU2 Car Sound Tuner has no settings (always on); shared by the game and the launcher: the car sets' conversion.
// Its patches: src/ug2/car_sound.cpp, src/ug2/native/car_sound.cpp, MOD_SWITCHES.

#include "car_sound_tuner.h"
#include "../carpack/lods/lods.h"
#include "../carpack/tpk/palette.h"
#include "../setting.h"

namespace ug2 { namespace modreq {

std::string carSetConversion()
{
    return carsound::ginConversion() + " " + carpack::tpk::paletteConversion() + " " + carpack::lods::conversion();
}

}}

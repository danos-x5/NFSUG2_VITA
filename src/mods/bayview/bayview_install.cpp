// Bayview's Best 2.0.1 alone through the combined installer: its options as a stack of one pack.

#include "bayview_install.h"
#include "bayview.h"

namespace ug2 { namespace bayview {

carpack::Options stackOptions(const Options& options)
{
    carpack::Options o;
    o.gameFolder = options.gameFolder;
    o.base = options.base;
    o.progress = options.progress;
    o.abort = options.abort;
    o.removeDamaged = options.removeDamaged;
    o.fault = options.fault;
    o.careerOverrides = options.corvetteWithImpreza;
    carpack::Choice c;
    c.pack = &pack();
    c.modRoot = options.modRoot;
    c.zip = options.zipSha256.empty() ? "-" : options.zipSha256;
    c.keys = options.keys;
    c.unlocked = options.unlocked;
    for (int car = 0; car < CarCount; ++car)
        if (options.cars[car])
            c.cars.insert(carKey(Car(car)));
    o.packs.push_back(c);
    return o;
}

bool ready(const Options& options, std::string* error)
{
    return carpack::ready(stackOptions(options), error);
}

bool install(const Options& options, std::string* error)
{
    return carpack::install(stackOptions(options), error);
}

bool update(const Options& options, std::string* error)
{
    return carpack::update(stackOptions(options), error);
}

bool installed(const std::string& gameFolder, bool cars[CarCount])
{
    const int bits = mods::bayviewInstalled(gameFolder);
    for (int c = 0; c < CarCount; ++c)
        cars[c] = (bits >> c) & 1;
    return bits != 0;
}

}}

#ifndef UG2_BVF_TEXTS_H_
#define UG2_BVF_TEXTS_H_

// Texts the Stage 6 features add to menus, by the game's language index (0 English .. 7 Danish; others English).
// Latin-1; '^' breaks a line in game text and '$' starts an icon, so prices carry none.

namespace ug2 { namespace bvf {

struct Texts
{
    const char* language;
    char separator;             // thousands
    const char* upDown;
    const char* storedCount;    // %d cars
    const char* storedAt;       // %d of %d
    const char* storedNone;
    const char* question;       // new car, price, old car
    const char* questionFree;   // new car, old car
    const char* button;         // the car lot's "trade this car?" button after the career
    const char* rachelPs;
    const char* handsOff;
    int endKeep;                // sentences of the game's end-of-career message kept
    const char* endNew;         // in place of its "no more events" part
    const char* photo;
};

const Texts& texts(int language);

}}

#endif /* !UG2_BVF_TEXTS_H_ */

#ifndef UG2_BVF_GARAGE_H_
#define UG2_BVF_GARAGE_H_

// Virtual Garage: career cars beyond the 5 garage slots, kept as the PC mod keeps them in
// <root>/virtual-garage/<safe profile>/NNNNNN_<CAR>.vgcar (64-byte header, then the 0x7F8-byte slot). Store changes wait
// for the game's next profile save. Works on host pointers to the career slots; no game access.

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace ug2 { namespace bvf { namespace garage {

const size_t SlotSize = 0x7f8, HeaderSize = 64;
const int Slots = 5;
// Slot fields.
const size_t Handle = 0x008, Rating = 0x00c, InUse = 0x010, SlotKind = 0x014, Model = 0x020, Parts = 0x024,
             Locked = 0x7f4, Occupied = 0x7f5;
// A car going into a slot takes +0x00C..+0x7F3: never the vtable, +4, the slot's handle or its lock.
const size_t CopyFrom = 0x00c, CopyTo = Locked;
const char Magic[8] = { 'N', 'F', 'U', '2', 'V', 'G', 'C', '1' };
const char RachelMarker[] = "rachel-cars.txt";

// A .vgcar file's bytes for a slot image.
std::string encode(const uint8_t* slot, const std::string& profile);
// False unless the file is a whole, valid stored car (an occupied career slot whose model matches the header's).
bool decode(const std::string& data, uint8_t* slot);
// The file's number: the digits it starts with, -1 for a file that is not a stored car.
long fileNumber(const std::string& name);
// "75,000", with the language's thousands separator (no $: in game text it starts an icon).
std::string formatPrice(int value, char separator);

struct Stored
{
    long number = 0;
    std::string path;           // empty while it waits in the queue
    int pending = -1;           // queue id
};

class Garage
{
public:
    // root: <data>/BayviewForever; name: a car model's folder name for file names.
    Garage(std::string root, std::function<std::string(uint32_t model)> name,
           std::function<void(const std::string&)> log);

    void setProfile(const std::string& profile);
    const std::string& profile() const { return m_profile; }
    std::string folder() const;         // empty without a usable profile name

    // The profile's cars, oldest first: files (minus queued deletes), then queued cars.
    std::vector<Stored> list() const;
    bool load(const Stored& car, uint8_t* slot) const;
    // Queue a car to be written at the next save; false without a profile folder.
    bool queueStore(const uint8_t* slot, const char* why, const char* tag = "");
    void queueRemove(const Stored& car);
    void queueRachelMarker();
    bool rachelGiven() const;
    bool hasPending() const;
    // The game saved the profile: write and delete. Returns the number of changes made.
    int flush();
    // A profile load went back to the last save.
    void discard();

    // Car select previews of stored cars in the garage slots. slots: host pointers of the 5 career slots.
    // UP (+1) / DOWN (-1) on slot n; usable: whether a stored car's model is in play. Returns false when nothing changed.
    bool step(uint8_t* const slots[Slots], int n, int direction, const std::function<bool(const uint8_t*)>& usable);
    bool previewing() const;
    bool previewing(int n) const { return m_preview[n].active; }
    int previewIndex(int n) const { return m_preview[n].index; }
    int previewCount() const { return static_cast<int>(m_list.size()); }
    void revert(uint8_t* const slots[Slots], const char* why);
    void commit(uint8_t* const slots[Slots]);
    // The originals while the game writes the profile, then the previews again.
    void beginSave(uint8_t* const slots[Slots]);
    void endSave(uint8_t* const slots[Slots]);

private:
    struct Write
    {
        int id;
        std::string folder;
        std::vector<uint8_t> image;
        std::string why, tag;
    };
    struct Preview
    {
        bool active = false;
        int index = -1;
        uint8_t original[SlotSize];
        uint8_t shown[SlotSize];
        bool swapped = false;
    };

    std::vector<Stored> files(const std::string& folder) const;
    void log(const std::string& line) const;

    std::string m_root, m_profile;
    std::function<std::string(uint32_t)> m_name;
    std::function<void(const std::string&)> m_log;
    std::vector<Write> m_writes;
    std::vector<std::string> m_deletes;
    std::string m_marker;
    int m_nextId = 1;
    Preview m_preview[Slots];
    std::vector<Stored> m_list;
};

void putCar(uint8_t* slot, const uint8_t* image);

}}}

#endif /* !UG2_BVF_GARAGE_H_ */

#include "canaveralitems.h"

namespace canaveral {

namespace {

struct Entry {
    const char* name;
    const char* donor;    // the Fallout 2 item it is built on
    const char* picture;  // the Tactics sprite with its inventory picture
    const char* description;
};

// Never reorder: an item's pid is its place in this list.
const Entry kItems[] = {
    {"AK-47", "Assault Rifle", "sprites/weapons/Rifles/AK-47.spr",
     "The rifle the Assault Rifle descends from: rugged, simple and everywhere before the war."},
    {"M-14 Rifle", "FN FAL", "sprites/weapons/Rifles/M-14 Rifle.spr",
     "An American battle rifle, heavy and accurate, the pattern for the Commonwealth's combat rifles."},
    {"Razor Glove", "Spiked Knuckles", "sprites/weapons/Unarmed/Razor Glove.spr",
     "A leather glove with blades along its knuckles."},
    {"Tiger Claws", "Spiked Knuckles", "sprites/weapons/Unarmed/Tiger Claws.spr",
     "Curved claws strapped across the palm."},
    {"Knuckleduster", "Brass Knuckles", "sprites/weapons/Unarmed/Knuckleduster.spr",
     "Heavy brass rings for the fingers."},
    {"Brotherhood Bracelet", "Dog Tags", "sprites/items/keys/BOS Bracelet Blue.spr",
     "A Brotherhood of Steel identification bracelet worn on the wrist."},
    {"Night Vision Goggles", "Mirrored Shades", "sprites/items/Sensory Enhancers/Night Vision Goggles.spr",
     "Pre-war goggles that gather what light there is."},
};

}  // namespace

int addCanaveralItems(ItemLibrary& items) {
    int added = 0;
    for (size_t i = 0; i < sizeof(kItems) / sizeof(kItems[0]); ++i) {
        const Entry& e = kItems[i];
        if (items.byName(e.name)) continue;  // already there
        const ItemProto* donor = items.byName(e.donor);
        if (!donor) continue;
        ItemProto p = *donor;
        p.pid = kCanaveralItemPids + int32_t(i);
        p.name = e.name;
        p.description = e.description;
        p.picture = e.picture;
        p.donorInventoryFid = donor->inventoryFid;
        p.inventoryFid = -1;
        added += items.add(p) ? 1 : 0;
    }
    return added;
}

}  // namespace canaveral

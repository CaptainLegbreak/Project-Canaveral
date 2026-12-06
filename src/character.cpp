#include "character.h"

#include <algorithm>

#include "balance.h"
#include "loadout.h"

namespace canaveral {

bool Character::create(const std::string& name, const Special& special, const std::vector<Trait>& traits,
                       const std::vector<Skill>& tags, Character* out, std::string* why) {
    auto fail = [&](const char* reason) {
        if (why) *why = reason;
        return false;
    };
    if (!special.valid()) return fail("each SPECIAL stat must be between 1 and 10");
    if (special.total() != 40) return fail("SPECIAL must spend exactly 40 points");
    if (traits.size() > size_t(kMaxTraits)) return fail("at most two traits");
    for (size_t i = 0; i < traits.size(); ++i)
        for (size_t j = 0; j < i; ++j)
            if (traits[i] == traits[j]) return fail("the same trait twice");
    if (tags.size() != size_t(kTagCount)) return fail("tag exactly three skills");
    Character c;
    c.name_ = name;
    c.base_ = special;
    c.traits_ = traits;
    c.skills_ = Skills(c.special());
    for (Skill s : tags) {
        if (c.skills_.tagged(s)) return fail("the same skill tagged twice");
        c.skills_.setTag(s, true);
    }
    c.hitPoints_ = c.maxHitPoints();
    *out = c;
    return true;
}

Special Character::special() const {
    Special s = base_;
    const Modifiers m = modifiers();
    for (int k = 0; k < kStatCount; ++k) s.values[size_t(k)] = std::clamp(s.values[size_t(k)] + m.special[size_t(k)], kStatMin, kStatMax);
    return s;
}

int Character::skill(Skill s) const { return skills_.value(s) + modifiers().allSkills; }

int Character::maxHitPoints() const {
    // Diablo II's life (balance.h) with what perks and traits add per level, or Fallout 2's hit points.
    if (balance().rules == Rules::Diablo2)
        return characterLife(special(), progress_.level) + (progress_.level - 1) * modifiers().hitPointsPerLevel;
    return derive(special()).hitPoints + progress_.hitPointsGained;
}

int Character::addExperience(int xp) {
    const Modifiers m = modifiers();
    const int before = progress_.level, hpBefore = maxHitPoints();
    const int gained = progress_.addExperience(xp, special(), m.perkEvery);
    // Traits that change what each level brings (Skilled's extra skill points, Gifted's fewer).
    for (int l = before + 1; l <= progress_.level; ++l) {
        progress_.skillPoints = std::max(0, progress_.skillPoints + m.skillPointsPerLevel);
        progress_.hitPointsGained += m.hitPointsPerLevel;
    }
    // The hit points a level adds come with it (the rest still has to heal).
    hitPoints_ += std::max(0, maxHitPoints() - hpBefore);
    return gained;
}

int Character::raiseSkill(Skill s, int steps) {
    int done = 0;
    while (done < steps && skills_.raise(s, &progress_.skillPoints)) ++done;
    return done;
}

bool Character::takePerk(Perk p, std::string* why) {
    if (progress_.perksAvailable <= 0) {
        if (why) *why = "no perk to take yet";
        return false;
    }
    if (!canTakePerk(p, perks_, progress_.level, special(), skills_)) {
        if (why) *why = "its requirements aren't met";
        return false;
    }
    const int hpBefore = maxHitPoints();
    perks_.add(p);
    --progress_.perksAvailable;
    skills_.setSpecial(special());
    hitPoints_ += std::max(0, maxHitPoints() - hpBefore);  // Lifegiver and the like heal what they add
    return true;
}

bool Character::wield(int32_t pid) {
    if (pid >= 0 && inventory_[pid] <= 0) return false;
    weapon_ = pid;
    return true;
}

bool Character::wear(int32_t pid) {
    if (pid >= 0 && inventory_[pid] <= 0) return false;
    armor_ = pid;
    return true;
}

bool Character::wieldGear(int index) {
    if (index < -1 || index >= int(gear_.size())) return false;
    wieldedGear_ = index;
    return true;
}

namespace {
float damagePerSecond(const Weapon& w) {
    const LootStats& l = w.loot;
    const float ed = 100.0f + l[Property::EnhancedDamage];
    float avg = (w.minDamage + w.maxDamage) * ed / 200.0f;
    const Property ranges[] = {Property::AddedDamage, Property::FireDamage, Property::ElectricalDamage,
                               Property::PlasmaDamage, Property::LaserDamage};
    for (Property p : ranges) avg += (l.lo[size_t(p)] + l.hi[size_t(p)]) / 2.0f;
    if (l[Property::TwoShot]) avg *= 1.0f + l[Property::TwoShot] / 100.0f;
    if (l[Property::DeadlyStrike]) avg *= 1.0f + l[Property::DeadlyStrike] / 100.0f;
    return avg / std::max(0.25f, w.secondsPerAttack);
}
}  // namespace

bool Character::wearGear(int index) {
    if (index < -1 || index >= int(gear_.size()) || (index >= 0 && !gear_[size_t(index)].armor)) return false;
    wornGear_ = index;
    return true;
}

std::string Character::wearBest(const ItemLibrary& items) {
    int best = -1;
    std::string name;
    for (const auto& [pid, n] : inventory_) {
        const ItemProto* p = items.byPid(pid);
        if (!p || n <= 0 || p->kind != ItemKind::Armor) continue;
        if (p->armor.armorClass > best) {
            best = p->armor.armorClass;
            name = p->name;
            armor_ = pid;
            wornGear_ = -1;
        }
    }
    for (size_t k = 0; k < gear_.size(); ++k) {
        if (!gear_[k].armor) continue;
        const ItemProto* p = items.byPid(gear_[k].pid);
        if (!p) continue;
        const int ac = p->armor.armorClass * (100 + gear_[k].value(Property::EnhancedDefense)) / 100 +
                       gear_[k].value(Property::Defense) + 2 * gear_[k].value(Property::ResistAll);
        if (ac > best) {
            best = ac;
            name = gear_[k].name;
            wornGear_ = int(k);
        }
    }
    return name;
}

std::string Character::wieldBest(const ItemLibrary& items) {
    float best = -1;
    std::string name;
    const Special sp = special();
    for (const auto& [pid, n] : inventory_) {
        const ItemProto* p = items.byPid(pid);
        if (!p || n <= 0 || p->kind != ItemKind::Weapon || p->weapon.minStrength > sp[Stat::Strength] + 2) continue;
        if (p->weapon.ammoCapacity == 0 && p->weapon.range1 > 2) continue;  // thrown
        const float dps = damagePerSecond(weaponFrom(*p));
        if (dps > best) {
            best = dps;
            name = p->name;
            weapon_ = pid;
            wieldedGear_ = -1;
        }
    }
    for (size_t k = 0; k < gear_.size(); ++k) {
        if (gear_[k].armor || (gear_[k].slot & kAccessory)) continue;
        const ItemProto* p = items.byPid(gear_[k].pid);
        if (!p || p->weapon.minStrength > sp[Stat::Strength] + 2) continue;
        Weapon w = weaponFrom(*p);
        applyLoot(gear_[k], &w);
        const float dps = damagePerSecond(w);
        if (dps > best) {
            best = dps;
            name = gear_[k].name;
            wieldedGear_ = int(k);
        }
    }
    return name;
}

bool Character::wearAccessory(int index) {
    if (index < 0 || index >= int(gear_.size()) || !(gear_[size_t(index)].slot & kAccessory)) return false;
    int slot = gear_[size_t(index)].slot;
    // Two rings: the second goes on the other hand.
    if (slot == kRing && accessories_.count(kRing) && accessories_[kRing] != index) slot = kRingSecond;
    accessories_[slot] = index;
    return true;
}

bool Character::wearAccessoryIn(int index, int slot) {
    if (index < 0 || index >= int(gear_.size())) return false;
    const int own = gear_[size_t(index)].slot;
    if (!(own & kAccessory) || !(own == slot || (own == kRing && slot == kRingSecond))) return false;
    unequip(index);
    accessories_[slot] = index;
    return true;
}

void Character::unequip(int index) {
    if (wieldedGear_ == index) wieldedGear_ = -1;
    if (wornGear_ == index) wornGear_ = -1;
    for (auto it = accessories_.begin(); it != accessories_.end();)
        it = it->second == index ? accessories_.erase(it) : std::next(it);
}

LootItem Character::drop(int index) {
    if (index < 0 || index >= int(gear_.size())) return {};
    unequip(index);
    const LootItem out = gear_[size_t(index)];
    gear_.erase(gear_.begin() + index);
    auto shift = [index](int& g) { if (g > index) --g; };
    shift(wieldedGear_);
    shift(wornGear_);
    for (auto& [slot, g] : accessories_) shift(g);
    return out;
}

int Character::accessoryIn(int slot) const {
    auto it = accessories_.find(slot);
    return it == accessories_.end() ? -1 : it->second;
}

int Character::wearBestAccessories() {
    std::map<int, std::pair<int, int>> best;  // slot -> (score, index)
    std::pair<int, int> secondRing{-1, -1};
    for (size_t k = 0; k < gear_.size(); ++k) {
        const LootItem& g = gear_[k];
        if (!(g.slot & kAccessory)) continue;
        const int score = int(g.quality) * 100 + int(g.properties.size()) * 10 + g.itemLevel;
        auto it = best.find(g.slot);
        if (it == best.end() || score > it->second.first) {
            if (g.slot == kRing && it != best.end()) secondRing = it->second;  // the old best is now second
            best[g.slot] = {score, int(k)};
        } else if (g.slot == kRing && score > secondRing.first) {
            secondRing = {score, int(k)};
        }
    }
    accessories_.clear();
    for (auto& [slot, b] : best) accessories_[slot] = b.second;
    if (secondRing.second >= 0) accessories_[kRingSecond] = secondRing.second;
    return int(accessories_.size());
}

int Character::magicFind() const {
    int mf = magicFindFromLuck(special()[Stat::Luck]);
    if (wieldedGear_ >= 0) mf += gear_[size_t(wieldedGear_)].value(Property::MagicFind);
    if (wornGear_ >= 0) mf += gear_[size_t(wornGear_)].value(Property::MagicFind);
    for (const auto& [slot, k] : accessories_) mf += gear_[size_t(k)].value(Property::MagicFind);
    return mf;
}

Critter Character::fighting(const ItemLibrary& items) const {
    Critter c;
    c.name = name_;
    c.special = special();
    c.mods = modifiers();
    const Derived d = derive(c.special);
    c.maxHitPoints = maxHitPoints();
    c.level = progress_.level;
    c.character = true;
    c.hitPoints = hitPoints_;
    c.armorClass = d.armorClass;
    for (int k = 0; k < kSkillCount; ++k)
        c.training[size_t(k)] = skills_.value(Skill(k)) - baseSkill(Skill(k), c.special);
    // The skill lines' abilities and Action Points as mana (abilities.h).
    {
        std::array<int, kSkillCount> percent{};
        for (int k = 0; k < kSkillCount; ++k) percent[size_t(k)] = skill(Skill(k));
        for (int l = 0; l < int(SkillLine::Count); ++l) c.linePercent[size_t(l)] = skillLinePercent(SkillLine(l), percent);
        c.abilities = abilitiesFor(percent);
        c.maxAp = maxActionPoints(c.special);
        c.ap = float(c.maxAp);
    }
    c.sneakBonus = c.training[size_t(Skill::Sneak)];
    c.weapon.name = "unarmed";
    c.weapon.maxDamage = std::max(2, 1 + d.meleeDamage);
    c.weapon.secondsPerAttack = 3 * kSecondsPerActionPoint;
    // The pack, with only the weapon in hand and the armour worn among the weapons and armour, so the loadout
    // picks those (and finds the ammunition, stimpaks, chems and grenades as it does for anyone).
    MapObject pack;
    for (const auto& [pid, n] : inventory_) {
        if (n <= 0) continue;
        const ItemProto* p = items.byPid(pid);
        if (!p) continue;
        const bool grenade = p->kind == ItemKind::Weapon && p->weapon.ammoCapacity == 0 && p->weapon.range1 > 2 &&
                             p->weapon.damageType == DamageType::Explosion;
        if (p->kind == ItemKind::Weapon && !grenade && pid != weapon_) continue;
        if (p->kind == ItemKind::Armor && pid != armor_) continue;
        MapObject::Held h;
        h.quantity = n;
        h.object.pid = pid;
        pack.inventory.push_back(h);
    }
    // A wielded drop: its base's ammunition from the pack, then its affixes.
    const LootItem* drop = wieldedGear_ >= 0 ? &gear_[size_t(wieldedGear_)] : nullptr;
    const LootItem* suit = wornGear_ >= 0 ? &gear_[size_t(wornGear_)] : nullptr;
    if (suit) {
        pack.inventory.erase(std::remove_if(pack.inventory.begin(), pack.inventory.end(),
                                            [&](const MapObject::Held& h) {
                                                const ItemProto* p = items.byPid(h.object.pid);
                                                return p && p->kind == ItemKind::Armor;
                                            }),
                             pack.inventory.end());
        MapObject::Held h;
        h.quantity = 1;
        h.object.pid = suit->pid;
        pack.inventory.push_back(h);
    }
    if (drop) {
        pack.inventory.erase(std::remove_if(pack.inventory.begin(), pack.inventory.end(),
                                            [&](const MapObject::Held& h) {
                                                const ItemProto* p = items.byPid(h.object.pid);
                                                return p && p->kind == ItemKind::Weapon && h.object.pid == weapon_;
                                            }),
                             pack.inventory.end());
        MapObject::Held h;
        h.quantity = 1;
        h.object.pid = drop->pid;
        pack.inventory.push_back(h);
    }
    equipFromInventory(c, pack, items);
    if (drop) {
        applyLoot(*drop, &c.weapon);
        applyLootToWielder(*drop, &c);
    }
    if (suit)
        if (const ItemProto* p = items.byPid(suit->pid)) applyArmorLoot(*suit, p->armor.armorClass, &c);
    for (const auto& [slot, k] : accessories_) applyAccessoryLoot(gear_[size_t(k)], &c);
    // Everything carried goes into the fight's pack (what was left out above too), so it is dropped or kept whole.
    c.inventory.clear();
    for (const auto& [pid, n] : inventory_)
        if (n > 0) c.inventory[pid] = n;
    c.packet.fleeAtHealthPercent = 0;
    c.packet.fleesWhenOutmatched = false;
    c.packet.callsForHelp = false;
    c.packet.preferredRange = c.weapon.range;
    c.packet.stimpakAtHealthPercent = c.stimpaks > 0 ? 40 : 0;
    return c;
}

void Character::afterFight(const Critter& c) {
    hitPoints_ = std::clamp(c.hitPoints, 0, maxHitPoints());
    inventory_.clear();
    for (const auto& [pid, n] : c.inventory)
        if (n > 0) inventory_[pid] = n;
    if (weapon_ >= 0 && !inventory_.count(weapon_)) weapon_ = -1;
    if (armor_ >= 0 && !inventory_.count(armor_)) armor_ = -1;
    addExperience(c.experienceEarned);
}

}  // namespace canaveral

#include "maprender.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cctype>
#include <climits>
#include <cstdio>

namespace canaveral {

namespace {

const char* kArtDirs[6] = {"ITEMS", "CRITTERS", "SCENERY", "WALLS", "TILES", "MISC"};

std::string upper(std::string s) {
    for (char& c : s) c = char(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

// Critter list entries look like "hmjmps,11": the base name, then the art it borrows from.
std::string critterBase(const std::string& entry) {
    const size_t comma = entry.find(',');
    return comma == std::string::npos ? entry : entry.substr(0, comma);
}

// The second field of a critters.lst entry: the critter whose art stands in for moves this one has no art for (the
// Chosen One's tribal art has no rifle, so with one in hand he is drawn as the jumpsuit art holding it, as in Fallout).
int critterAlias(const std::string& entry) {
    const size_t comma = entry.find(',');
    if (comma == std::string::npos) return -1;
    return std::atoi(entry.c_str() + comma + 1);
}

}  // namespace

MapRenderer::MapRenderer(DatArchive* master, DatArchive* critters) : master_(master), critters_(critters) {
    std::vector<uint8_t> b;
    if (master_->read("COLOR.PAL", &b)) parsePalette(b, &palette_);
    if (master_->read("ART\\TILES\\TILES.LST", &b)) tiles_ = parseList(b);
    for (int t = 0; t < 6; ++t) {
        DatArchive* dat = (t == 1) ? critters_ : master_;
        if (dat && dat->read(std::string("ART\\") + kArtDirs[t] + "\\" + kArtDirs[t] + ".LST", &b))
            lists_[t] = parseList(b);
    }
}

const Frm* MapRenderer::load(DatArchive* dat, const std::string& path) {
    if (!dat) return nullptr;
    auto it = cache_.find(path);
    if (it != cache_.end()) return &it->second;
    if (failed_.count(path)) return nullptr;
    std::vector<uint8_t> b;
    Frm f;
    if (!(dat->read(path, &b) && parseFrm(b, &f))) {
        // Some animations (critters' deaths) keep each direction in its own file, .FR0 to .FR5.
        bool all = path.size() > 4 && path.compare(path.size() - 4, 4, ".FRM") == 0;
        for (int d = 0; all && d < 6; ++d) {
            Frm one;
            std::string p = path;
            p[p.size() - 1] = char('0' + d);
            if (!(dat->read(p, &b) && parseFrm(b, &one))) all = false;
            else {
                if (d == 0) {
                    f.fps = one.fps;
                    f.actionFrame = one.actionFrame;
                    f.framesPerDirection = one.framesPerDirection;
                }
                f.shiftX[d] = one.shiftX[0];
                f.shiftY[d] = one.shiftY[0];
                f.directions[d] = std::move(one.directions[0]);
            }
        }
        if (!all) {
            failed_[path] = true;
            return nullptr;
        }
    }
    return &(cache_[path] = std::move(f));
}

const Frm* MapRenderer::tileArt(int id) {
    if (id <= 1 || id >= int(tiles_.size())) return nullptr;  // 1 is the empty tile
    return load(master_, "ART\\TILES\\" + upper(tiles_[id]));
}

const Frm* MapRenderer::objectArt(int32_t fid) {
    const int type = int(fidType(fid));
    if (type < 0 || type >= 6) return nullptr;
    const int index = fid & 0xFFF;
    if (index >= int(lists_[type].size())) return nullptr;
    if (type == int(ObjType::Critter)) {
        // Base name plus the two letters of the animation (and the weapon in hand), falling back to standing.
        const std::string base = "ART\\CRITTERS\\" + upper(critterBase(lists_[type][index]));
        const int anim = (fid >> 16) & 0xFF, weapon = (fid >> 12) & 0xF;
        if (anim || weapon) {
            const std::string code = critterAnimationCode(anim, weapon);
            if (!code.empty() && !failed_.count(base + code + ".FRM"))
                if (const Frm* f = load(critters_, base + code + ".FRM")) return f;
            // Critters without a throwing move reach out with the use-item one instead.
            if (anim == 18)
                if (const Frm* f = load(critters_, base + critterAnimationCode(11, 0) + ".FRM")) return f;
            ++fallbacks_;
        }
        return load(critters_, base + "AA.FRM");
    }
    return load(master_, std::string("ART\\") + kArtDirs[type] + "\\" + upper(lists_[type][index]));
}

int MapRenderer::aliasOf(int critterIndex) const {
    const int type = int(ObjType::Critter);
    if (critterIndex < 0 || critterIndex >= int(lists_[type].size())) return -1;
    const int alias = critterAlias(lists_[type][size_t(critterIndex)]);
    return alias >= 0 && alias < int(lists_[type].size()) && alias != critterIndex ? alias : -1;
}

std::string critterAnimationCode(int anim, int weapon) {
    // Fallout's critter art names: the first letter is the weapon in hand for standing, walking and weapon moves
    // ('D' knife onwards), 'B' for falls and deaths, 'R' for the rare deaths, else 'A'; the second is the move.
    std::string s(2, 'A');
    if (anim >= 38 && anim <= 47) {
        if (weapon <= 0) return "";
        s[0] = char('D' + weapon - 1);
        s[1] = char('C' + anim - 38);
    } else if (anim >= 48) {
        s[0] = 'R';
        s[1] = char('A' + anim - 48);
    } else if (anim >= 20 && anim <= 35) {
        s[0] = 'B';
        s[1] = char('A' + anim - 20);
    } else {
        s[1] = char('A' + anim);
        if (anim <= 1 && weapon > 0) s[0] = char('D' + weapon - 1);
    }
    return s;
}

bool tileInFrontOf(int tile1, int tile2) {
    HexGrid g;
    const ScreenPos a = g.toScreen(g.posOf(tile1)), b = g.toScreen(g.posOf(tile2));
    return double(b.x - a.x) <= double(b.y - a.y) * -4.0;
}

bool tileToRightOf(int tile1, int tile2) {
    HexGrid g;
    const ScreenPos a = g.toScreen(g.posOf(tile1)), b = g.toScreen(g.posOf(tile2));
    return double(b.x - a.x) <= double(b.y - a.y) * 1.3333333333333335;
}

namespace {

// Whether a wall or piece of scenery at `tile` hides the player at `player`, following its prototype's extended
// flags (which side of the wall it faces) as Fallout decides it.
bool hidesPlayer(int tile, int player, uint32_t ext, bool transEnd) {
    if ((ext & 0x8000000) || (ext & 0x80000000)) {
        return tileInFrontOf(tile, player) && !(tileToRightOf(tile, player) && transEnd);
    }
    if (ext & 0x10000000) return tileInFrontOf(tile, player) || tileToRightOf(player, tile);
    if (ext & 0x20000000) return tileInFrontOf(tile, player) && tileToRightOf(player, tile);
    return tileToRightOf(player, tile) && !(tileInFrontOf(player, tile) && transEnd);
}

}  // namespace

Image MapRenderer::render(const FalloutMap& map, const MapContents& contents, int elevation,
                          const RenderOptions& opt) {
    HexGrid grid;
    std::vector<Sprite> sprites;
    missing_ = 0;
    missingFids_.clear();
    fallbacks_ = 0;
    const auto& squares = map.squares[elevation];
    auto addSquares = [&](bool roof) {
        if (squares.empty()) return;
        for (int y = 0; y < FalloutMap::kSquareSize; ++y)
            for (int x = FalloutMap::kSquareSize - 1; x >= 0; --x) {
                const MapSquare& s = squares[y * FalloutMap::kSquareSize + x];
                const bool hidden =
                    roof && !opt.hiddenRoofs.empty() && opt.hiddenRoofs[size_t(y) * FalloutMap::kSquareSize + x];
                if (hidden && opt.hiddenRoofAlpha <= 0) continue;
                const Frm* f = tileArt(roof ? s.roof : s.floor);
                if (!f) continue;
                Sprite sp{roof ? roofToScreen(x, y) : floorToScreen(x, y), &f->directions[0][0]};
                if (hidden) sp.alpha = std::min(128, opt.hiddenRoofAlpha);
                if (opt.light) {
                    sp.light = opt.light->ambient;
                    sp.floor = !roof;
                }
                sprites.push_back(sp);
            }
    };
    if (opt.floors) addSquares(false);
    if (opt.objects) {
        std::vector<const MapObject*> objs;
        for (const MapObject& o : contents.objects[elevation]) {
            if (o.tile < 0 || (o.flags & 0x01)) continue;  // inside an inventory, or hidden
            if (!opt.markers && pidType(o.pid) == ObjType::Misc) continue;
            objs.push_back(&o);
        }
        // Flat objects (floor decals, blood) first, then by hex the way Fallout walks its object lists.
        std::stable_sort(objs.begin(), objs.end(), [](const MapObject* a, const MapObject* b) {
            const bool fa = (a->flags & 0x08) != 0, fb = (b->flags & 0x08) != 0;
            if (fa != fb) return fa;
            return a->tile < b->tile;
        });
        for (const MapObject* o : objs) {
            const Frm* f = objectArt(o->fid);
            if (!f) {
                ++missing_;
                missingFids_.push_back(o->fid);
                continue;
            }
            const int rot = std::clamp(int(o->rotation), 0, 5);
            const auto& frames = f->directions[rot];
            if (frames.empty()) continue;
            const FrmFrame& fr = frames[std::clamp(int(o->frame), 0, int(frames.size()) - 1)];
            // Bottom centre of the frame on the hex's centre, moved by the art's shift and the object's offset.
            ScreenPos c = grid.centerOnScreen(grid.posOf(o->tile));
            c.x += f->shiftX[rot] + o->x;
            c.y += f->shiftY[rot] + o->y;
            bool egg = false;
            const ObjType t = pidType(o->pid);
            if (opt.eggTile >= 0 && opt.protos && (t == ObjType::Wall || t == ObjType::Scenery) && !(o->flags & 0xFC000))
                egg = hidesPlayer(o->tile, opt.eggTile, opt.protos->extendedFlagsOf(o->pid), (o->flags & 0x10000000) != 0);
            sprites.push_back({{c.x - fr.width / 2, c.y - fr.height + 1}, &fr, egg, opt.light ? opt.light->at(o->tile) : 65536,
                               false, o->remap});
        }
    }
    if (opt.roofs) addSquares(true);

    int minX = INT_MAX, minY = INT_MAX, maxX = INT_MIN, maxY = INT_MIN;
    const bool viewed = opt.view.width > 0 && opt.view.height > 0;
    if (viewed) {
        minX = opt.view.x;
        minY = opt.view.y;
        maxX = minX + opt.view.width;
        maxY = minY + opt.view.height;
        // Only what reaches the view.
        sprites.erase(std::remove_if(sprites.begin(), sprites.end(),
                                     [&](const Sprite& s) {
                                         return s.pos.x >= maxX || s.pos.y >= maxY || s.pos.x + s.frame->width <= minX ||
                                                s.pos.y + s.frame->height <= minY;
                                     }),
                      sprites.end());
    } else {
        for (const Sprite& s : sprites) {
            minX = std::min(minX, s.pos.x);
            minY = std::min(minY, s.pos.y);
            maxX = std::max(maxX, s.pos.x + s.frame->width);
            maxY = std::max(maxY, s.pos.y + s.frame->height);
        }
    }
    Image img;
    if (!viewed && sprites.empty()) return img;
    img.width = maxX - minX;
    img.height = maxY - minY;
    img.origin = {minX, minY};
    img.rgb.assign(size_t(img.width) * img.height * 3, 0);
    // The egg mask: interface art 2, its bottom centre on the player's hex.
    const FrmFrame* eggFrame = nullptr;
    ScreenPos eggPos{};
    // The see-through circle's middle: the player's body, about 30 pixels above his hex's centre.
    ScreenPos seeMid{};
    if (opt.eggTile >= 0 && opt.seeThroughRadius > 0) {
        seeMid = grid.centerOnScreen(grid.posOf(opt.eggTile));
        seeMid.y -= 30;
    }
    if (opt.eggTile >= 0 && opt.seeThroughRadius <= 0) {
        std::vector<uint8_t> b;
        if (intrface_.empty() && master_->read("ART\\INTRFACE\\INTRFACE.LST", &b)) intrface_ = parseList(b);
        const Frm* egg = intrface_.size() > 2 ? load(master_, "ART\\INTRFACE\\" + upper(intrface_[2])) : nullptr;
        if (egg && !egg->directions[0].empty()) {
            eggFrame = &egg->directions[0][0];
            ScreenPos c = grid.centerOnScreen(grid.posOf(opt.eggTile));
            c.x += egg->shiftX[0];
            c.y += egg->shiftY[0];
            eggPos = {c.x - eggFrame->width / 2, c.y - (eggFrame->height - 1)};
        }
    }
    // The hex under a screen pixel, for lighting floors.
    auto lightTile = [&](int sx, int sy) {
        const HexPos p = grid.fromScreen({sx, sy});
        return grid.contains(p) ? grid.tileOf(p) : -1;
    };
    for (const Sprite& s : sprites) {
        const FrmFrame& fr = *s.frame;
        for (int j = 0; j < fr.height; ++j)
            for (int i = 0; i < fr.width; ++i) {
                uint8_t c = fr.pixels[size_t(j) * fr.width + i];
                if (!c) continue;
                if (s.remap) c = s.remap[c];
                if (s.pos.x + i < minX || s.pos.y + j < minY || s.pos.x + i >= maxX || s.pos.y + j >= maxY) continue;
                uint8_t* o = &img.rgb[(size_t(s.pos.y - minY + j) * img.width + (s.pos.x - minX + i)) * 3];
                int light = s.light;
                if (s.floor) light = opt.light->at(lightTile(s.pos.x + i, s.pos.y + j));
                const Rgb lit{uint8_t(palette_[c].r * light / 65536), uint8_t(palette_[c].g * light / 65536),
                              uint8_t(palette_[c].b * light / 65536)};
                int m = 0;
                if (s.egg && eggFrame) {
                    const int ex = s.pos.x + i - eggPos.x, ey = s.pos.y + j - eggPos.y;
                    if (ex >= 0 && ey >= 0 && ex < eggFrame->width && ey < eggFrame->height)
                        m = std::min(128, int(eggFrame->pixels[size_t(ey) * eggFrame->width + ex]));
                } else if (s.egg && opt.seeThroughRadius > 0) {
                    // The soft circle: faded at its middle half, easing back to solid at its edge.
                    const float dx = float(s.pos.x + i - seeMid.x), dy = float(s.pos.y + j - seeMid.y);
                    const float d = std::sqrt(dx * dx + dy * dy) / float(opt.seeThroughRadius);
                    if (d < 1.0f) {
                        const float k = d <= 0.5f ? 0.0f : (d - 0.5f) / 0.5f;
                        m = std::max(1, int(opt.seeThroughAlpha + (128 - opt.seeThroughAlpha) * k));
                    }
                }
                if (s.alpha < 128) m = m ? m * s.alpha / 128 : std::max(1, s.alpha);
                if (m == 0) {
                    o[0] = lit.r;
                    o[1] = lit.g;
                    o[2] = lit.b;
                } else {
                    // Mask values weigh the wall against what's behind it, out of 128.
                    o[0] = uint8_t((lit.r * m + o[0] * (128 - m)) / 128);
                    o[1] = uint8_t((lit.g * m + o[1] * (128 - m)) / 128);
                    o[2] = uint8_t((lit.b * m + o[2] * (128 - m)) / 128);
                }
            }
    }
    return img;
}

RenderOptions::View viewCenteredOn(int tile, int width, int height) {
    HexGrid grid;
    const ScreenPos c = grid.centerOnScreen(grid.posOf(tile));
    return {c.x - width / 2, c.y - height / 2, width, height};
}

bool writePpm(const Image& img, const std::string& path) {
    std::FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    std::fprintf(f, "P6\n%d %d\n255\n", img.width, img.height);
    std::fwrite(img.rgb.data(), 1, img.rgb.size(), f);
    std::fclose(f);
    return true;
}

}  // namespace canaveral

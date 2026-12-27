/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * File: whd_gen_hexen.cpp
 * Description: whd_gen for MD/Hexen's and MD/Heretic's level packs
 *              (tools/ravenpack.py).
 *
 * rp2040-doom's whd_gen knows Doom's sprites, textures, vpatches, sounds
 * and map format by name. Its compressors are what matters here and they
 * do not care which game they are fed, so this includes the upstream
 * source whole, unpatched, and gives it another main(): the names come
 * from a list the pack tool writes, and every lump that is not art or
 * sound is passed through as it is, because the pack tool has already put
 * it in the form the engine reads (rp/src/doom/raven/hx_map.h).
 *
 *   whd_gen_hexen IN.wad OUT.whx NAMES.txt
 *
 * NAMES.txt has one "kind NAME" per line, in the order of the engine's
 * numbering: sprite, texture, lump (a lump looked up by name), splash
 * (a full screen picture), and vpatch, which also says how to pack
 * it: "vpatch NAME run16" (run64, alpha16) or "vpatch NAME -" for
 * a number with no lump. "frame SPRT B A" shows SPRT's frame A in place of
 * its frame B, which the pack leaves out.
 *
 *   whd_gen_hexen --sounds IN.wad OUT.raw
 *
 * compresses the sounds alone, for the file they are streamed from.
 */

#define main whd_gen_doom_main
#include "whd_gen.cpp"
#undef main

#include <fstream>
#include <sstream>

struct vpatch_kind {
    std::vector<std::string> names;
    int colors;
    bool runs;
};

/* S_END's table, as upstream's convert_sprites writes it: where each
 * sprite's frames start, then one entry per frame. Its frames must all be
 * there; these may be missing (0x7fff) or borrow another's picture. */
static void hexen_convert_sprites(wad &wad, const std::vector<std::string> &sprites,
                                  const std::map<std::pair<std::string, int>, int> &aliases) {
    const int s_start = wad.get_lump_index("s_start"), s_end = wad.get_lump_index("s_end");
    std::map<std::string, std::map<int, uint16_t>> frames;
    for (int l = s_start + 1; l < s_end; l++) {
        lump sprite;
        if (!wad.get_lump(l, sprite)) continue;
        const std::string name = to_upper(sprite.name);
        if (name.length() != 6 || name[5] != '0') fail("sprite %s has rotations", name.c_str());
        frames[name.substr(0, 4)][name[4] - 'A'] = l - (s_start + 1);
    }
    for (const auto &a : aliases) {
        auto &f = frames[a.first.first];
        if (!f.count(a.second)) fail("no frame %d of %s", a.second, a.first.first.c_str());
        f[a.first.second] = f[a.second];
    }
    std::vector<uint8_t> index, table;
    int count = 0;
    for (const auto &s : sprites) {
        append_field(index, (uint16_t) (sprites.size() + 1 + count));
        const auto it = frames.find(s);
        if (it == frames.end()) continue;
        for (int f = 0; f <= it->second.rbegin()->first; f++, count++) {
            append_field(table, it->second.count(f) ? it->second[f] : (uint16_t) 0x7fff);
        }
    }
    append_field(index, (uint16_t) (sprites.size() + 1 + count));
    index.insert(index.end(), table.begin(), table.end());
    lump l;
    wad.get_lump("S_END", l);
    l.data = index;
    wad.update_lump(l);
}

static void hexen_convert(const char *wad_name, const char *out_name, const char *names_name) {
    std::map<std::string, vpatch_kind> kinds = {
            {"run16", {{}, 16, true}}, {"run64", {{}, 64, true}},
            {"alpha16", {{}, 16, false}},
    };
    std::vector<std::string> sprites, splashes;
    std::map<std::pair<std::string, int>, int> aliases;
    special_textures.clear();
    special_flats.clear();
    vpatch_names.clear();
    sfx_lumpnames.clear();

    std::ifstream names(names_name);
    if (!names) fail("cannot read %s", names_name);
    for (std::string line; std::getline(names, line);) {
        std::istringstream in(line);
        std::string kind, name, how;
        if (!(in >> kind >> name)) continue;
        if (kind == "sprite") sprites.push_back(name);
        else if (kind == "texture") special_textures.push_back(name);
        else if (kind == "lump") name_required.insert(name);
        else if (kind == "splash") {
            splashes.push_back(name);
            name_required.insert(name);
        } else if (kind == "frame" && in >> how) {
            std::string with;
            if (!(in >> with)) fail("bad line %s", line.c_str());
            aliases[{name, how[0] - 'A'}] = with[0] - 'A';
        } else if (kind == "vpatch" && in >> how) {
            vpatch_names.push_back(name);
            if (how != "-") {
                auto it = kinds.find(how);
                if (it == kinds.end()) fail("bad vpatch kind in %s", line.c_str());
                it->second.names.push_back(name);
            }
        } else fail("bad line in %s: %s", names_name, line.c_str());
    }

    auto wad = wad::read(wad_name);
    const char *pos = strrchr(wad_name, '/');
    wad.set_name(pos ? pos + 1 : wad_name);

    convert_textures(wad);
    convert_patches(wad, "p_start", "p_end");

    // Lump numbers of the vpatches, in the engine's order (0 for none).
    std::vector<uint8_t> vpatch_lookup;
    for (const auto &n : vpatch_names) {
        append_field(vpatch_lookup, (uint16_t) std::max(wad.get_lump_index(n), 0));
    }
    lump l;
    if (!wad.get_lump("p_start", l)) fail("missing P_START");
    l.data = vpatch_lookup;
    wad.update_lump(l);

    hexen_convert_sprites(wad, sprites, aliases);
    std::vector<uint8_t> sprite_metadata;
    const int s_start = wad.get_lump_index("s_start"), s_end = wad.get_lump_index("s_end");
    for (int s = s_start + 1; s < s_end; s++) {
        uint32_t metadata = 0;
        if (wad.get_lump(s, l)) {
            auto ph = get_field<patch_header>(l.data, 0);
            if (ph.width > 0x3ff || ph.leftoffset < -0x400 || ph.leftoffset > 0x3ff ||
                ph.topoffset < -0x400 || ph.topoffset > 0x3ff)
                fail("sprite %s: size or offset out of range", l.name.c_str());
            metadata = ph.width | (ph.leftoffset << 21u) | ((0x7ffu & ph.topoffset) << 10u);
        }
        append_field(sprite_metadata, metadata);
    }
    if (!wad.get_lump("s_start", l)) fail("missing S_START");
    l.data = sprite_metadata;
    wad.update_lump(l);
    convert_patches(wad, "s_start", "s_end");

    for (const auto &n : splashes) {
        const int num = wad.get_lump(n, l);
        if (!num) fail("missing %s", n.c_str());
        convert_patch(wad, num - 1, l);
    }
    for (const auto &k : kinds) {
        convert_vpatches(wad, k.second.names, k.second.colors, k.second.runs);
    }
    convert_flats(wad);

    for (const char *n : {"PLAYPAL", "COLORMAP", "TEXTURE1", "P_START", "S_START", "S_END",
                          "F_START", "F_END"})
        name_required.insert(n);
    wad.write_whd(out_name, name_required, 0, super_tiny);

    // What the pack tool reads back: the final size of every lump.
    for (const auto &e : wad.get_lumps()) {
        printf("LUMP %d %s %d\n", e.first, e.second.name.c_str(), (int) e.second.data.size());
    }
}

/* Every sound in a WAD, one after another without its 8 byte header: the
 * ADPCM blocks the game streams. */
static void hexen_sounds(const char *wad_name, const char *out_name) {
    auto wad = wad::read(wad_name);
    std::ofstream out(out_name, std::ios::binary);
    for (auto &e : wad.get_lumps()) {
        if (!convert_sound(e)) fail("cannot convert sound %s", e.second.name.c_str());
        const auto &d = e.second.data;
        out.write((const char *) d.data() + 8, (std::streamsize) d.size() - 8);
        printf("LUMP %d %s %d\n", e.first, e.second.name.c_str(), (int) d.size() - 8);
    }
    if (!out) fail("cannot write %s", out_name);
}

int main(int argc, const char **argv) {
    if (argc != 4) {
        fprintf(stderr, "usage: whd_gen_hexen IN.wad OUT.whx NAMES.txt\n"
                        "       whd_gen_hexen --sounds IN.wad OUT.raw\n");
        return 1;
    }
    try {
        if (!strcmp(argv[1], "--sounds")) hexen_sounds(argv[2], argv[3]);
        else hexen_convert(argv[1], argv[2], argv[3]);
    } catch (std::exception &e) {
        std::cerr << e.what() << "\n";
        return 1;
    }
    return 0;
}

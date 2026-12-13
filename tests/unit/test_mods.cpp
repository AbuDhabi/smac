// Mod discovery, manifests and the art-path override (platform/modding.h, platform/win32.h).
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "platform/modding.h"
#include "platform/win32.h"
#include "unit.h"

namespace fs = std::filesystem;

namespace {

struct TempRoot {
    fs::path path;
    explicit TempRoot(const char* name) : path(fs::temp_directory_path() / (std::string("opensmac_mods_") + name)) {
        fs::remove_all(path);
        fs::create_directories(path);
    }
    ~TempRoot() {
        platform::set_mod_roots({});
        std::error_code ec;
        fs::remove_all(path, ec);
    }
};

struct ModRoots {
    explicit ModRoots(const std::vector<std::string>& roots) { platform::set_mod_roots(roots); }
    ~ModRoots() { platform::set_mod_roots({}); }
};

struct SaveCwd {
    fs::path old = fs::current_path();
    explicit SaveCwd(const fs::path& dir) { fs::current_path(dir); }
    ~SaveCwd() { fs::current_path(old); }
};

void write(const fs::path& path, const std::string& text) {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
}

// The minimum PCX header and palette the mod loader checks (it does not decode the pixels).
void write_pcx(const fs::path& path, int w, int h) {
    std::string data(0x80 + 0x300, 0);
    auto u16 = [&](int at, int v) { data[at] = (char)(v & 0xFF); data[at + 1] = (char)(v >> 8); };
    data[0] = 10;
    data[1] = 5;
    data[2] = 1;
    data[3] = 8;
    u16(8, w - 1);
    u16(10, h - 1);
    data[0x41] = 1;
    u16(0x42, 32);
    write(path, data);
}

std::string resolve(const std::string& path) {
    char out[1024] = "";
    platform::resolve_path(path.c_str(), out, sizeof(out));
    return out;
}

#ifndef OPENSMAC_SOURCE_DIR
#define OPENSMAC_SOURCE_DIR "."
#endif

}  // namespace

TEST_CASE("mods: manifest defaults and validation") {
    TempRoot root("manifest");
    fs::path path = root.path / "mod.ini";
    write(path, "[mod]\nname=Test mod\n");
    mods::Mod m;
    std::string error, warning;
    REQUIRE(mods::parse_manifest(path.u8string(), &m, &error, &warning));
    CHECK(error.empty());
    CHECK(warning.empty());
    CHECK(m.name == "Test mod");
    CHECK(m.enabled);
    CHECK(m.style == mods::Style::kIsometric);
    CHECK(m.pixelate == 0);  // no opinion
    CHECK(m.tiles_file == "topdown.pcx");
    CHECK(m.tile_width == 32);
    CHECK(m.tile_height == 32);
    CHECK(m.tile_columns == 8);

    write(path,
          "[mod]\nname=Other\nenabled=0\nmap_style=topdown\npixelate=2\n[tiles]\nfile=tiles.pcx\nwidth=16\n"
          "height=20\ncolumns=8\n");
    REQUIRE(mods::parse_manifest(path.u8string(), &m, &error, &warning));
    CHECK(!m.enabled);
    CHECK(m.style == mods::Style::kTopdown);
    CHECK(m.pixelate == 2);
    CHECK(m.tiles_file == "tiles.pcx");
    CHECK(m.tile_width == 16);
    CHECK(m.tile_height == 20);
    CHECK(m.tile_columns == 8);

    write(path, "[mod]\nname=Bad\npixelate=99\n");
    REQUIRE(mods::parse_manifest(path.u8string(), &m, &error, &warning));
    CHECK(m.pixelate == 0);

    write(path, "[mod]\nname=Bad\nmap_style=sideways\n[tiles]\nfile=tiles.pcx\n");
    REQUIRE(mods::parse_manifest(path.u8string(), &m, &error, &warning));
    CHECK(m.style == mods::Style::kIsometric);
    CHECK(warning.find("unknown map_style") != std::string::npos);

    write(path, "[mod]\nname=Bad\n[tiles]\nfile=../secret.pcx\n");
    CHECK(!mods::parse_manifest(path.u8string(), &m, &error, &warning));

    write(path, "[mod]\n[tiles]\n");
    CHECK(!mods::parse_manifest(path.u8string(), &m, &error, &warning));
    CHECK(error.find("name") != std::string::npos);
}

TEST_CASE("mods: discovery, order, disabled mods and the tilesheet") {
    TempRoot root("discover");
    fs::path mods = root.path / "mods";
    write(mods / "z-last" / "mod.ini",
          "[mod]\nname=Last\nmap_style=topdown\npixelate=3\n[tiles]\nfile=tiles.pcx\nwidth=16\nheight=16\n");
    write_pcx(mods / "z-last" / "tiles.pcx", 128, 64);
    write(mods / "a-first" / "mod.ini", "[mod]\nname=First\nmap_style=topdown\npixelate=2\n[tiles]\nfile=tiles.pcx\n");
    write_pcx(mods / "a-first" / "tiles.pcx", 256, 128);
    write(mods / "m-off" / "mod.ini", "[mod]\nname=Off\nenabled=0\n");
    write(mods / "broken" / "mod.ini", "[mod]\ndescription=no name\n");
    write(mods / "empty" / "readme.txt", "not a mod");

    mods::Loaded loaded = mods::load(mods.u8string());
    REQUIRE(loaded.mods.size() == 2);
    CHECK(loaded.mods[0].name == "First");
    CHECK(loaded.mods[1].name == "Last");
    CHECK(loaded.style == mods::Style::kTopdown);
    CHECK(loaded.style_mod == 0);
    CHECK(loaded.tiles_mod == 0);
    CHECK(loaded.pixelate == 3);  // the highest-priority mod's choice wins
    CHECK(loaded.mods[1].tile_columns == 8);  // derived from the 256 px wide sheet
    CHECK(loaded.warnings.size() >= 2);       // broken manifest and the conflicting style

    CHECK(mods::load("").mods.empty());
    CHECK(mods::load((root.path / "missing").u8string()).mods.empty());
}

TEST_CASE("mods: bundled sample mod") {
    fs::path root = fs::path(OPENSMAC_SOURCE_DIR) / "tests/data/mods";
    mods::Loaded loaded = mods::load(root.u8string());
    REQUIRE(loaded.mods.size() == 1);
    CHECK(loaded.warnings.empty());
    CHECK(loaded.style == mods::Style::kTopdown);
    CHECK(loaded.tiles_mod == 0);
    CHECK(loaded.mods[0].name == "Top-down demo");
    CHECK(loaded.mods[0].tile_width == 32);
    CHECK(loaded.mods[0].tile_height == 32);
    CHECK(loaded.mods[0].tile_columns == 8);
    CHECK(fs::is_regular_file(mods::file_path(loaded.mods[0], loaded.mods[0].tiles_file)));
}

TEST_CASE("mods: shipped Classic Tiles mod") {
    fs::path root = fs::path(OPENSMAC_SOURCE_DIR) / "mods";
    mods::Loaded loaded = mods::load(root.u8string());
    auto it = std::find_if(loaded.mods.begin(), loaded.mods.end(),
                           [](const mods::Mod& m) { return m.name == "Classic Tiles"; });
    REQUIRE(it != loaded.mods.end());  // other mods in a player's mods/ folder are fine
    const mods::Mod& mod = *it;
    CHECK(mod.style == mods::Style::kTopdown);
    CHECK(mod.pixelate == 0);
    CHECK(mod.tile_width == 16);
    CHECK(mod.tile_height == 16);
    CHECK(mod.tile_columns == 16);
    CHECK(mod.tile_sheet_palette);
    CHECK(mod.art_sheet_palette);
    REQUIRE(mod.fonts.size() == 2);
    CHECK(mod.fonts[0].file == "font_body.pcx");
    CHECK(mod.fonts[0].ascent == 5);
    CHECK(mod.fonts[1].file == "font.pcx");
    CHECK(mod.fonts[1].ascent == 7);
    CHECK(mod.font_scale == 2);
    CHECK(loaded.fonts_mod >= 0);

    fs::path dir = mod.dir;
    CHECK(fs::is_regular_file(dir / "README.md"));
    CHECK(fs::is_regular_file(dir / "generate.py"));
    CHECK(fs::is_regular_file(dir / "ui.py"));
    CHECK(fs::is_regular_file(dir / "font.py"));
    // The interface art replaces game files: each must have the original's size, which the
    // game's cut positions assume.
    struct Art {
        const char* file;
        int w, h;
    };
    for (Art a : {Art{"console2_A.pcx", 1024, 257}, Art{"console_A.pcx", 800, 257}, Art{"interface.pcx", 750, 900},
                  Art{"console_x2_a.pcx", 800, 600}, Art{"console_x_a.pcx", 800, 600}, Art{"iface_up2_A.pcx", 535, 96},
                  Art{"iface_down2_A.pcx", 535, 96}, Art{"iface_up_A.pcx", 311, 96}, Art{"iface_down_A.pcx", 311, 96},
                  Art{"menu.pcx", 800, 259}, Art{"menu2.pcx", 800, 259},
                  Art{"Cursor.pcx", 1024, 768}, Art{"Icons.pcx", 800, 600}, Art{"multi.pcx", 800, 259}, Art{"newicons.pcx", 800, 600},
                  Art{"aliencit.pcx", 441, 107}, Art{"font.pcx", 128, 128}, Art{"font_body.pcx", 96, 96}}) {
        CAPTURE(a.file);
        std::ifstream in(dir / a.file, std::ios::binary);
        std::string b((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        REQUIRE(b.size() > 0x80 + 0x300);
        auto at = [&](int o) { return (uint8_t)b[o] | ((uint8_t)b[o + 1] << 8); };
        CHECK(at(8) - at(4) + 1 == a.w);
        CHECK(at(10) - at(6) + 1 == a.h);
    }
    std::string sheet = mods::file_path(mod, mod.tiles_file);
    REQUIRE(fs::is_regular_file(sheet));
    std::string bytes;
    {
        std::ifstream in(sheet, std::ios::binary);
        bytes.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    REQUIRE(bytes.size() > 0x80 + 0x300);
    CHECK((uint8_t)bytes[0] == 10);  // PCX 8-bit, one plane, with a 256-colour palette
    CHECK((uint8_t)bytes[1] == 5);
    CHECK((uint8_t)bytes[2] == 1);
    CHECK((uint8_t)bytes[3] == 8);
    auto u16 = [&](int at) { return (uint8_t)bytes[at] | ((uint8_t)bytes[at + 1] << 8); };
    CHECK(u16(8) == 255);   // 256x208 sheet: 16 columns x 13 rows of 16x16 cells
    CHECK(u16(10) == 207);
    CHECK((uint8_t)bytes[bytes.size() - 0x301] == 12);  // the palette marker
}

TEST_CASE("mods: [tiles] palette") {
    TempRoot root("palette");
    fs::path path = root.path / "mod.ini";
    write(path, "[mod]\nname=A\n[tiles]\npalette=Sheet\n");
    mods::Mod m;
    std::string error, warning;
    REQUIRE(mods::parse_manifest(path.u8string(), &m, &error, &warning));
    CHECK(m.tile_sheet_palette);
    write(path, "[mod]\nname=A\n");
    REQUIRE(mods::parse_manifest(path.u8string(), &m, &error, &warning));
    CHECK_FALSE(m.tile_sheet_palette);
    warning.clear();
    write(path, "[mod]\nname=A\n[tiles]\npalette=rgb\n");
    REQUIRE(mods::parse_manifest(path.u8string(), &m, &error, &warning));
    CHECK_FALSE(m.tile_sheet_palette);
    CHECK_FALSE(warning.empty());
    // [font] faces: FILE:ASCENT, comma-separated; bad entries are skipped with a warning.
    warning.clear();
    write(path, "[mod]\nname=A\n[font]\nfaces=a.pcx:8, b.pcx:6, ../x.pcx:3, c.pcx\n");
    REQUIRE(mods::parse_manifest(path.u8string(), &m, &error, &warning));
    REQUIRE(m.fonts.size() == 2);
    CHECK(m.fonts[0].file == "a.pcx");
    CHECK(m.fonts[1].ascent == 6);
    CHECK(m.fonts[0].offset_y == -1);
    CHECK_FALSE(warning.empty());
    // [font] offset=X,Y, and a face's own vertical offset as FILE:ASCENT:DY.
    warning.clear();
    write(path, "[mod]\nname=A\n[font]\nfaces=a.pcx:5, b.pcx:7:0\noffset=1,2\n");
    REQUIRE(mods::parse_manifest(path.u8string(), &m, &error, &warning));
    CHECK(m.font_offset_x == 1);
    CHECK(m.font_offset_y == 2);
    REQUIRE(m.fonts.size() == 2);
    CHECK(m.fonts[0].ascent == 5);
    CHECK(m.fonts[0].offset_y == -1);
    CHECK(m.fonts[1].ascent == 7);
    CHECK(m.fonts[1].offset_y == 0);
    CHECK(warning.empty());
    // FILE:ASCENT:DY:MIN, DY empty for the [font] offset.
    write(path, "[mod]\nname=A\n[font]\nfaces=a.pcx:5, b.pcx:7::18\n");
    REQUIRE(mods::parse_manifest(path.u8string(), &m, &error, &warning));
    REQUIRE(m.fonts.size() == 2);
    CHECK(m.fonts[0].min_pixels == 0);
    CHECK(m.fonts[1].offset_y == -1);
    CHECK(m.fonts[1].min_pixels == 18);
    write(path, "[mod]\nname=A\n[font]\noffset=9,1\n");
    REQUIRE(mods::parse_manifest(path.u8string(), &m, &error, &warning));
    CHECK(m.font_offset_x == 0);
    CHECK_FALSE(warning.empty());
    // [art] palette is separate.
    write(path, "[mod]\nname=A\n[art]\npalette=sheet\n");
    REQUIRE(mods::parse_manifest(path.u8string(), &m, &error, &warning));
    CHECK(m.art_sheet_palette);
    CHECK_FALSE(m.tile_sheet_palette);
    // [art] pixelate: a trimmed, lower-cased list of file names.
    write(path, "[mod]\nname=A\n[art]\npixelate= NEWICONS.PCX , facs/*.pcx\n");
    REQUIRE(mods::parse_manifest(path.u8string(), &m, &error, &warning));
    REQUIRE(m.art_pixelate.size() == 2);
    CHECK(m.art_pixelate[0] == "newicons.pcx");
    CHECK(m.art_pixelate[1] == "facs/*.pcx");
    platform::set_mod_pixelate(m.art_pixelate);
    CHECK(platform::mod_pixelate("NewIcons.pcx"));
    CHECK(platform::mod_pixelate("facs\\Hab.PCX"));
    CHECK_FALSE(platform::mod_pixelate("newicons.pcx.bak"));
    CHECK_FALSE(platform::mod_pixelate("projs/hab.pcx"));
    platform::set_mod_pixelate({});
    CHECK_FALSE(platform::mod_pixelate("newicons.pcx"));
}

TEST_CASE("mods: art paths are overridden by priority, other paths are not") {
    TempRoot root("override");
    fs::path game = root.path / "game", low = root.path / "low", high = root.path / "high";
    write(game / "TEXTURE.PCX", "original");
    write(game / "alpha.txt", "rules");
    write(low / "texture.pcx", "low");
    write(high / "Texture.pcx", "high");
    SaveCwd cwd(game);
    ModRoots roots({high.u8string(), low.u8string()});

    CHECK(resolve("TEXTURE.PCX") == (high / "Texture.pcx").u8string());
    CHECK(resolve("texture.pcx") == (high / "Texture.pcx").u8string());
    CHECK(resolve("alpha.txt") == "alpha.txt");  // relative paths stay relative when not overridden
    CHECK(resolve("saves/game.sav").find("game.sav") != std::string::npos);

    // Sheet-palette mods: their files are recognised, and the unmodded path is the game's file.
    platform::set_mod_sheet_palette_roots({high.u8string()});
    CHECK(platform::mod_art_sheet_palette(resolve("TEXTURE.PCX").c_str()));
    CHECK_FALSE(platform::mod_art_sheet_palette((low / "texture.pcx").u8string().c_str()));
    char out[1024];
    platform::resolve_path_unmodded("TEXTURE.PCX", out, sizeof(out));
    CHECK(fs::equivalent(fs::path(out), game / "TEXTURE.PCX"));
    platform::set_mod_sheet_palette_roots({});

    platform::set_mod_roots({low.u8string(), high.u8string()});
    CHECK(resolve("TEXTURE.PCX") == (low / "texture.pcx").u8string());
    platform::set_mod_roots({});
    CHECK(resolve("TEXTURE.PCX") == "TEXTURE.PCX");
}

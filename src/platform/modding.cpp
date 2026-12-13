// Mod discovery and manifest parsing (see modding.h).
#include "platform/modding.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <system_error>

#include "platform/win32.h"

namespace fs = std::filesystem;

namespace mods {
namespace {

std::string lower(std::string s) {
    for (char& c : s)
        if (c >= 'A' && c <= 'Z') c += 32;
    return s;
}

std::string ini_string(const std::string& path, const char* key, const char* def) {
    char buf[512] = "";
    win32::GetPrivateProfileStringA("mod", key, def, buf, sizeof(buf), path.c_str());
    return buf;
}

int32_t ini_int(const std::string& path, const char* section, const char* key, int32_t def, int32_t lo, int32_t hi) {
    char buf[64] = "";
    win32::GetPrivateProfileStringA(section, key, std::to_string(def).c_str(), buf, sizeof(buf), path.c_str());
    int32_t v = std::atoi(buf);
    return v < lo || v > hi ? def : v;
}

// PCX files loaded by the game have a 128-byte header and a 768-byte palette at the end.
bool pcx_size(const std::string& path, int32_t* width, int32_t* height) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    uint8_t h[128];
    if (!f.read(reinterpret_cast<char*>(h), sizeof(h))) return false;
    f.seekg(0, std::ios::end);
    std::streamoff size = f.tellg();
    if (size < 0x80 + 0x300 || h[0] != 10 || h[3] != 8 || (h[0x41] != 1 && h[0x41] != 0)) return false;
    auto u16 = [&](int i) { return (int32_t)(h[i] | h[i + 1] << 8); };
    *width = u16(8) - u16(4) + 1;
    *height = u16(10) - u16(6) + 1;
    return *width > 0 && *height > 0;
}

void note(std::vector<std::string>* warnings, const std::string& text) {
    if (warnings) warnings->push_back(text);
}

void note(std::string* warning, const std::string& text) {
    if (warning) *warning = text;
}

}  // namespace

bool parse_manifest(const std::string& path, Mod* out, std::string* error, std::string* warning) {
    if (!out) return false;
    *out = Mod();
    if (!platform::host_stat(path.c_str(), nullptr, nullptr)) {
        if (error) *error = "missing mod.ini";
        return false;
    }
    out->name = ini_string(path, "name", "");
    out->version = ini_string(path, "version", "");
    out->description = ini_string(path, "description", "");
    out->enabled = lower(ini_string(path, "enabled", "1")) != "0";
    out->pixelate = ini_int(path, "mod", "pixelate", 0, 0, 8);
    std::string style = lower(ini_string(path, "map_style", "iso"));
    if (style == "topdown") out->style = Style::kTopdown;
    else if (style != "iso") note(warning, "unknown map_style '" + style + "', using iso");

    char buf[512] = "";
    win32::GetPrivateProfileStringA("tiles", "file", "topdown.pcx", buf, sizeof(buf), path.c_str());
    out->tiles_file = buf;
    out->tile_width = ini_int(path, "tiles", "width", 32, 1, 512);
    out->tile_height = ini_int(path, "tiles", "height", 32, 1, 512);
    out->tile_columns = ini_int(path, "tiles", "columns", 8, 0, 256);
    win32::GetPrivateProfileStringA("tiles", "palette", "game", buf, sizeof(buf), path.c_str());
    std::string palette = lower(buf);
    out->tile_sheet_palette = palette == "sheet";
    if (palette != "sheet" && palette != "game") note(warning, "unknown [tiles] palette '" + palette + "', using game");
    win32::GetPrivateProfileStringA("art", "palette", "game", buf, sizeof(buf), path.c_str());
    palette = lower(buf);
    out->art_sheet_palette = palette == "sheet";
    if (palette != "sheet" && palette != "game") note(warning, "unknown [art] palette '" + palette + "', using game");
    win32::GetPrivateProfileStringA("art", "pixelate", "", buf, sizeof(buf), path.c_str());
    for (std::string list = buf; !list.empty();) {
        size_t comma = list.find(',');
        std::string item = list.substr(0, comma);
        list = comma == std::string::npos ? "" : list.substr(comma + 1);
        while (!item.empty() && item.front() == ' ') item.erase(0, 1);
        while (!item.empty() && item.back() == ' ') item.pop_back();
        if (!item.empty()) out->art_pixelate.push_back(lower(item));
    }
    out->font_scale = ini_int(path, "font", "scale", 1, 1, 8);
    win32::GetPrivateProfileStringA("font", "offset", "0,0", buf, sizeof(buf), path.c_str());
    {
        int32_t ox = 0, oy = 0;
        if (std::sscanf(buf, "%d , %d", &ox, &oy) != 2 || ox < 0 || oy < 0 || ox > 4 || oy > 4) {
            note(warning, std::string("bad [font] offset '") + buf + "', using 0,0");
            ox = oy = 0;
        }
        out->font_offset_x = ox;
        out->font_offset_y = oy;
    }
    win32::GetPrivateProfileStringA("font", "faces", "", buf, sizeof(buf), path.c_str());
    for (std::string list = buf; !list.empty();) {
        size_t comma = list.find(',');
        std::string item = list.substr(0, comma);
        list = comma == std::string::npos ? "" : list.substr(comma + 1);
        while (!item.empty() && item.front() == ' ') item.erase(0, 1);
        while (!item.empty() && item.back() == ' ') item.pop_back();
        size_t colon = item.find(':');
        Mod::FontFace face;
        face.file = item.substr(0, colon);
        face.ascent = colon == std::string::npos ? 0 : std::atoi(item.c_str() + colon + 1);
        size_t colon2 = colon == std::string::npos ? colon : item.find(':', colon + 1);
        size_t colon3 = colon2 == std::string::npos ? colon2 : item.find(':', colon2 + 1);
        if (colon2 != std::string::npos && colon2 + 1 < item.size() && item[colon2 + 1] != ':')
            face.offset_y = std::max(0, std::min(4, std::atoi(item.c_str() + colon2 + 1)));
        if (colon3 != std::string::npos) face.min_pixels = std::max(0, std::atoi(item.c_str() + colon3 + 1));
        if (face.file.empty() || face.file.find("..") != std::string::npos || face.file[0] == '/' || face.ascent <= 0)
            note(warning, "bad [font] face '" + item + "' (FILE:ASCENT inside the mod folder), ignored");
        else
            out->fonts.push_back(face);
    }

    if (out->name.empty()) {
        if (error) *error = "no [mod] name";
        return false;
    }
    if (out->tiles_file.empty()) {
        if (error) *error = "empty [tiles] file";
        return false;
    }
    if (out->tiles_file.find("..") != std::string::npos ||
        (!out->tiles_file.empty() && out->tiles_file[0] == '/')) {
        if (error) *error = "the tilesheet must be a file inside the mod folder";
        return false;
    }
    return true;
}

std::string file_path(const Mod& m, const std::string& file) {
    if (m.dir.empty()) return file;
    std::string dir = m.dir;
    while (!dir.empty() && (dir.back() == '/' || dir.back() == '\\')) dir.pop_back();
    return dir + "/" + file;
}

Loaded load(const std::string& root) {
    Loaded result;
    if (root.empty()) return result;
    std::error_code ec;
    if (!fs::is_directory(fs::u8path(root), ec)) return result;

    std::vector<std::pair<std::string, fs::path>> folders;  // lower-case name, path
    for (fs::directory_iterator it(fs::u8path(root), ec), end; !ec && it != end; it.increment(ec)) {
        if (!it->is_directory(ec)) continue;
        std::string name = it->path().filename().u8string();
        folders.push_back({lower(name), it->path()});
    }
    std::sort(folders.begin(), folders.end(), [](const auto& a, const auto& b) { return a.first < b.first; });

    for (const auto& entry : folders) {
        fs::path manifest = entry.second / "mod.ini";
        if (!fs::is_regular_file(manifest, ec)) continue;
        Mod m;
        std::string error, warning;
        if (!parse_manifest(manifest.u8string(), &m, &error, &warning)) {
            note(&result.warnings, entry.first + ": " + error + " (mod skipped)");
            continue;
        }
        if (!warning.empty()) note(&result.warnings, entry.first + ": " + warning);
        if (!m.enabled) continue;
        m.dir = entry.second.u8string();
        if (m.style == Style::kTopdown) {
            int32_t w = 0, h = 0;
            std::string sheet = file_path(m, m.tiles_file);
            if (!pcx_size(sheet, &w, &h)) {
                note(&result.warnings, entry.first + ": no usable tilesheet " + m.tiles_file + " (using iso)");
                m.style = Style::kIsometric;
            } else {
                if (m.tile_columns <= 0) m.tile_columns = std::max(1, w / m.tile_width);
                if (w < m.tile_columns * m.tile_width || h < m.tile_height) {
                    note(&result.warnings, entry.first + ": tilesheet smaller than its cell grid (using iso)");
                    m.style = Style::kIsometric;
                }
            }
        }
        int index = (int)result.mods.size();
        result.mods.push_back(m);
        // The highest-priority mod that asks for a pixel scale wins; a mod with no opinion leaves
        // an earlier mod's choice alone.
        if (m.pixelate > 0) result.pixelate = m.pixelate;
        if (!m.fonts.empty()) result.fonts_mod = index;
        if (m.style == Style::kTopdown && result.style_mod < 0) {
            result.style = Style::kTopdown;
            result.style_mod = index;
            result.tiles_mod = index;
        } else if (m.style == Style::kTopdown) {
            note(&result.warnings, entry.first + ": another mod already provides the top-down style");
        }
    }
    return result;
}

}  // namespace mods

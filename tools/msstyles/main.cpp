// msstyles-tool: inspect .msstyles/.theme, render a part image.
//   msstyles-tool inspect <file.msstyles> [--json]
//   msstyles-tool theme <file.theme>
//   msstyles-tool render <file.msstyles> --image <name>
//       --out <file.ppm> [--width N] [--height N]
//       [--margins l,t,r,b] [--frames N] [--frame N]
//       [--blur N] [--opacity N]
// No Microsoft assets are bundled; supply your own theme files.
#include "msstyles.hpp"
#include <cstdio>
#include <fstream>
#include <iostream>
using namespace msstyles;
static std::vector<uint8_t> read_file(const char* path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in),
            std::istreambuf_iterator<char>()};
}
static std::string json_escape(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (c == '"' || c == '\\') { out += '\\'; out += c; }
        else if ((unsigned char)c < 0x20) {
            char buf[8]; snprintf(buf, sizeof buf, "\\u%04x", c); out += buf;
        } else out += c;
    }
    return out;
}
static int inspect(const char* path, bool json) {
    auto bytes = read_file(path);
    if (bytes.empty()) { std::cerr << "cannot read " << path << "\n"; return 1; }
    PeInfo pe = parse_pe(bytes);
    if (!pe.error.empty()) { std::cerr << pe.error << "\n"; return 1; }
    std::map<std::string, int> by_type;
    for (auto& r : pe.resources) by_type[r.type]++;
    if (json) {
        std::cout << "{\"machine\":" << pe.machine
                  << ",\"pe32plus\":" << (pe.is64 ? "true" : "false")
                  << ",\"resources\":[";
        bool first = true;
        for (auto& r : pe.resources) {
            if (!first) std::cout << ",";
            first = false;
            std::cout << "{\"type\":\"" << json_escape(r.type)
                      << "\",\"name\":\"" << json_escape(r.name)
                      << "\",\"language\":" << r.language
                      << ",\"size\":" << r.data.size()
                      << ",\"detected\":\"" << r.detected << "\"";
            if (auto img = decode_image(r))
                std::cout << ",\"width\":" << img->width
                          << ",\"height\":" << img->height;
            if (r.type == "COLOR" || r.type == "SIZE" ||
                r.type == "MARGINS") {
                std::cout << ",\"int32\":[";
                for (size_t i = 0; i + 4 <= r.data.size() && i < 64; i += 4) {
                    if (i) std::cout << ",";
                    std::cout << (int32_t)rd32(r.data, i);
                }
                std::cout << "],\"semantics\":\"unknown (undocumented)\"";
            }
            if (r.type == "STREAM" || r.type == "CMAP" ||
                r.type == "VARIANT" || r.type == "RMAP" ||
                r.type == "BCMAP" || r.type == "VMAP") {
                std::cout << ",\"strings\":[";
                auto strings = extract_strings(r.data);
                for (size_t i = 0; i < strings.size() && i < 64; ++i) {
                    if (i) std::cout << ",";
                    std::cout << "\"" << json_escape(strings[i]) << "\"";
                }
                std::cout << "],\"semantics\":\"unknown (undocumented)\"";
            }
            std::string text = resource_text(r);
            if (!text.empty()) {
                ThemeFile ini = parse_ini(text);
                std::cout << ",\"sections\":[";
                for (size_t i = 0; i < ini.sections.size(); ++i) {
                    if (i) std::cout << ",";
                    std::cout << "\"" << json_escape(ini.sections[i].first)
                              << "\"";
                }
                std::cout << "]";
            }
            std::cout << "}";
        }
        std::cout << "]}\n";
        return 0;
    }
    std::cout << "PE " << (pe.is64 ? "32+" : "32") << " machine=0x"
              << std::hex << pe.machine << std::dec << " resources="
              << pe.resources.size() << "\n";
    for (auto& kv : by_type)
        std::cout << "  " << kv.first << ": " << kv.second << "\n";
    for (auto& r : pe.resources) {
        std::cout << r.type << "/" << r.name << " lang=" << r.language
                  << " size=" << r.data.size() << " " << r.detected;
        if (auto img = decode_image(r))
            std::cout << " " << img->width << "x" << img->height;
        std::cout << "\n";
        if (r.type == "STREAM" || r.type == "CMAP")
            for (auto& s : extract_strings(r.data))
                std::cout << "    string: " << s << "\n";
        std::string text = resource_text(r);
        if (!text.empty())
            for (auto& s : parse_ini(text).sections)
                std::cout << "    section: [" << s.first << "]\n";
    }
    return 0;
}
static int theme(const char* path) {
    auto bytes = read_file(path);
    if (bytes.empty()) { std::cerr << "cannot read " << path << "\n"; return 1; }
    std::string text;
    if (bytes.size() >= 2 && bytes[0] == 0xFF && bytes[1] == 0xFE)
        text = utf16_to_utf8(bytes.data() + 2, bytes.size() - 2);
    else text.assign(bytes.begin(), bytes.end());
    ThemeFile t = parse_ini(text);
    for (auto& s : t.sections) {
        std::cout << "[" << s.first << "]\n";
        for (auto& kv : s.second)
            std::cout << "  " << kv.first << "=" << kv.second << "\n";
    }
    if (auto p = t.get("VisualStyles", "Path"))
        std::cout << "visual style path: " << *p << "\n";
    return 0;
}
static int render(int argc, char** argv) {
    const char* path = argv[2];
    std::string image_name, out_path;
    int width = 320, height = 120, frames = 1, frame = 0;
    int blur_radius = 0, opacity = 255;
    Margins m{8, 8, 8, 8};
    for (int i = 3; i + 1 < argc; i += 2) {
        std::string k = argv[i], v = argv[i + 1];
        if (k == "--image") image_name = v;
        else if (k == "--out") out_path = v;
        else if (k == "--width") width = atoi(v.c_str());
        else if (k == "--height") height = atoi(v.c_str());
        else if (k == "--frames") frames = atoi(v.c_str());
        else if (k == "--frame") frame = atoi(v.c_str());
        else if (k == "--blur") blur_radius = atoi(v.c_str());
        else if (k == "--opacity") opacity = atoi(v.c_str());
        else if (k == "--margins")
            sscanf(v.c_str(), "%d,%d,%d,%d", &m.left, &m.top, &m.right,
                   &m.bottom);
    }
    if (image_name.empty() || out_path.empty()) {
        std::cerr << "render needs --image and --out\n"; return 1;
    }
    PeInfo pe = parse_pe(read_file(path));
    if (!pe.error.empty()) { std::cerr << pe.error << "\n"; return 1; }
    for (auto& r : pe.resources) {
        if (r.name != image_name) continue;
        auto img = decode_image(r);
        if (!img) { std::cerr << "image not decodable: " << r.detected
                              << "\n"; return 1; }
        Image part = slice_frame(*img, frames, frame);
        Image canvas; canvas.width = width; canvas.height = height;
        canvas.rgba.resize((size_t)width * height * 4);
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x) {
                uint8_t* t = canvas.px(x, y);
                int checker = ((x / 16) + (y / 16)) % 2;
                t[0] = checker ? 200 : 120; t[1] = checker ? 220 : 160;
                t[2] = 255; t[3] = 255;
            }
        if (blur_radius > 0)
            draw_glass(canvas, 10, 10, width - 20, height - 20,
                       blur_radius, 180, 210, 240, 90);
        draw_9slice(canvas, part, 20, 20, width - 40, height - 40, m,
                    opacity);
        std::ofstream out(out_path, std::ios::binary);
        out << "P6\n" << width << " " << height << "\n255\n";
        for (int i = 0; i < width * height; ++i)
            out.write((const char*)&canvas.rgba[(size_t)i * 4], 3);
        std::cout << "wrote " << out_path << " from " << r.type << "/"
                  << r.name << " " << img->width << "x" << img->height
                  << "\n";
        return 0;
    }
    std::cerr << "image resource not found: " << image_name << "\n";
    return 1;
}
int main(int argc, char** argv) {
    if (argc < 3) {
        std::cerr << "usage: msstyles-tool inspect|theme|render <file> "
                     "[options]\n";
        return 1;
    }
    std::string cmd = argv[1];
    if (cmd == "inspect")
        return inspect(argv[2], argc > 3 && std::string(argv[3]) == "--json");
    if (cmd == "theme") return theme(argv[2]);
    if (cmd == "render") return render(argc, argv);
    std::cerr << "unknown command " << cmd << "\n";
    return 1;
}

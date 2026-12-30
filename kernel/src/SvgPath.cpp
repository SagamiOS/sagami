#include "sagami/kernel/SvgPath.hpp"

// Port of the SagamiLinux C parser (src/wm/svg.c + svg_fill.c),
// itself a port of the SagamiOS-Rust no_std parser. Only the
// freestanding adaptations are new: fixed buffers instead of heap
// allocation, a local number parser instead of strtod, and small
// trig approximations instead of libm (accuracy is ample for
// flattening 24-unit icon paths).
namespace sagami::kernel {
namespace {

constexpr float kPi = 3.14159265f;

float fabsF(float v) { return v < 0.0f ? -v : v; }
float fmaxF(float a, float b) { return a > b ? a : b; }

float sqrtF(float v) {
    if (v <= 0.0f) return 0.0f;
    float guess = v > 1.0f ? v : 1.0f;
    for (int i = 0; i < 24; ++i) {
        guess = 0.5f * (guess + v / guess);
    }
    return guess;
}

float sinF(float v) {
    while (v > kPi) v -= 2.0f * kPi;
    while (v < -kPi) v += 2.0f * kPi;
    const float v2 = v * v;
    return v * (1.0f - v2 / 6.0f + v2 * v2 / 120.0f - v2 * v2 * v2 / 5040.0f);
}

float cosF(float v) { return sinF(v + kPi / 2.0f); }

float atanF(float v) {
    // Range-reduce with the half-angle identity, then a Taylor series.
    int halvings = 0;
    while (fabsF(v) > 0.25f && halvings < 4) {
        v = v / (1.0f + sqrtF(1.0f + v * v));
        ++halvings;
    }
    const float v2 = v * v;
    float result = v * (1.0f - v2 / 3.0f + v2 * v2 / 5.0f - v2 * v2 * v2 / 7.0f);
    return result * static_cast<float>(1 << halvings);
}

float atan2F(float y, float x) {
    if (x > 0.0f) return atanF(y / x);
    if (x < 0.0f) return atanF(y / x) + (y >= 0.0f ? kPi : -kPi);
    if (y > 0.0f) return kPi / 2.0f;
    if (y < 0.0f) return -kPi / 2.0f;
    return 0.0f;
}

struct Parser {
    const char* text = nullptr;
    size_t pos = 0;
    float scale = 1.0f;
    SvgPoint* points = nullptr;
    size_t* starts = nullptr;
    size_t count = 0;
    size_t polygons = 0;
    size_t current_start = 0;
    SvgPoint point {};
    SvgPoint start {};
    SvgPoint prev_cubic {};
    SvgPoint prev_quad {};
    bool has_prev_cubic = false;
    bool has_prev_quad = false;

    bool pushPoint(SvgPoint p) {
        if (count >= SvgPath::kMaxPoints) return false;
        points[count++] = {p.x * scale, p.y * scale};
        return true;
    }
    bool finishPolygon() {
        if (count - current_start < 2) {
            count = current_start;
            return true;
        }
        if (polygons >= SvgPath::kMaxPolygons) return false;
        starts[polygons++] = current_start;
        current_start = count;
        return true;
    }
    void skipSeparators() {
        while (text[pos] == ' ' || text[pos] == ',' || text[pos] == '\t' || text[pos] == '\n') {
            ++pos;
        }
    }
    bool hasNumber() {
        skipSeparators();
        const char c = text[pos];
        return (c >= '0' && c <= '9') || c == '+' || c == '-' || c == '.';
    }
    bool number(float& out) {
        skipSeparators();
        size_t i = pos;
        bool negative = false;
        if (text[i] == '+' || text[i] == '-') {
            negative = text[i] == '-';
            ++i;
        }
        double value = 0.0;
        bool any = false;
        while (text[i] >= '0' && text[i] <= '9') {
            value = value * 10.0 + static_cast<double>(text[i] - '0');
            ++i;
            any = true;
        }
        if (text[i] == '.') {
            ++i;
            double place = 0.1;
            while (text[i] >= '0' && text[i] <= '9') {
                value += static_cast<double>(text[i] - '0') * place;
                place *= 0.1;
                ++i;
                any = true;
            }
        }
        if (!any) return false;
        if (text[i] == 'e' || text[i] == 'E') {
            size_t j = i + 1;
            bool exp_negative = false;
            if (text[j] == '+' || text[j] == '-') {
                exp_negative = text[j] == '-';
                ++j;
            }
            if (text[j] >= '0' && text[j] <= '9') {
                int exponent = 0;
                while (text[j] >= '0' && text[j] <= '9') {
                    exponent = exponent * 10 + (text[j] - '0');
                    ++j;
                }
                double factor = 1.0;
                for (int e = 0; e < exponent; ++e) factor *= 10.0;
                value = exp_negative ? value / factor : value * factor;
                i = j;
            }
        }
        pos = i;
        out = static_cast<float>(negative ? -value : value);
        return true;
    }
    bool flag(int& out) {
        skipSeparators();
        if (text[pos] != '0' && text[pos] != '1') return false;
        out = text[pos++] == '1' ? 1 : 0;
        return true;
    }
    bool moveTo(SvgPoint p) {
        if (!finishPolygon()) return false;
        point = start = p;
        return pushPoint(p);
    }
    bool lineTo(SvgPoint p) {
        if (count == current_start) {
            if (!pushPoint(point)) return false;
            start = point;
        }
        point = p;
        return pushPoint(p);
    }
    bool readPoint(SvgPoint base, SvgPoint& out) {
        float x = 0.0f;
        float y = 0.0f;
        if (!number(x) || !number(y)) return false;
        out = {base.x + x, base.y + y};
        return true;
    }
    float distance(SvgPoint a, SvgPoint b) {
        return sqrtF((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y));
    }
    bool cubicTo(SvgPoint c1, SvgPoint c2, SvgPoint end) {
        const SvgPoint from = point;
        const float length = distance(from, c1) + distance(c1, c2) + distance(c2, end);
        int steps = static_cast<int>(length * scale / 0.75f);
        steps = steps < 6 ? 6 : steps > 64 ? 64 : steps;
        for (int i = 1; i <= steps; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(steps);
            const float u = 1.0f - t;
            const SvgPoint p {
                u * u * u * from.x + 3.0f * u * u * t * c1.x + 3.0f * u * t * t * c2.x + t * t * t * end.x,
                u * u * u * from.y + 3.0f * u * u * t * c1.y + 3.0f * u * t * t * c2.y + t * t * t * end.y,
            };
            if (!pushPoint(p)) return false;
        }
        point = end;
        prev_cubic = c2;
        has_prev_cubic = true;
        return true;
    }
    bool quadTo(SvgPoint control, SvgPoint end) {
        const SvgPoint from = point;
        const float length = distance(from, control) + distance(control, end);
        int steps = static_cast<int>(length * scale / 0.75f);
        steps = steps < 6 ? 6 : steps > 48 ? 48 : steps;
        for (int i = 1; i <= steps; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(steps);
            const float u = 1.0f - t;
            const SvgPoint p {
                u * u * from.x + 2.0f * u * t * control.x + t * t * end.x,
                u * u * from.y + 2.0f * u * t * control.y + t * t * end.y,
            };
            if (!pushPoint(p)) return false;
        }
        point = end;
        prev_quad = control;
        has_prev_quad = true;
        return true;
    }
    // Elliptical arc, endpoint to centre conversion (SVG spec F.6.5).
    bool arcTo(float rx, float ry, float rotation, int large, int sweep, SvgPoint end) {
        const SvgPoint from = point;
        if (rx == 0.0f || ry == 0.0f || (from.x == end.x && from.y == end.y)) {
            return lineTo(end);
        }
        rx = fabsF(rx);
        ry = fabsF(ry);
        const float phi = rotation * kPi / 180.0f;
        const float sin_phi = sinF(phi);
        const float cos_phi = cosF(phi);
        const float dx = (from.x - end.x) / 2.0f;
        const float dy = (from.y - end.y) / 2.0f;
        const float x1 = cos_phi * dx + sin_phi * dy;
        const float y1 = -sin_phi * dx + cos_phi * dy;
        const float lambda = x1 * x1 / (rx * rx) + y1 * y1 / (ry * ry);
        if (lambda > 1.0f) {
            rx *= sqrtF(lambda);
            ry *= sqrtF(lambda);
        }
        const float sign = large == sweep ? -1.0f : 1.0f;
        const float num = rx * rx * ry * ry - rx * rx * y1 * y1 - ry * ry * x1 * x1;
        const float den = rx * rx * y1 * y1 + ry * ry * x1 * x1;
        const float factor = sign * sqrtF(fmaxF(num, 0.0f) / fmaxF(den, 1e-12f));
        const float cx1 = factor * rx * y1 / ry;
        const float cy1 = factor * -ry * x1 / rx;
        const SvgPoint centre {
            cos_phi * cx1 - sin_phi * cy1 + (from.x + end.x) / 2.0f,
            sin_phi * cx1 + cos_phi * cy1 + (from.y + end.y) / 2.0f,
        };
        const float start_angle = atan2F((y1 - cy1) / ry, (x1 - cx1) / rx);
        float delta = atan2F((-y1 - cy1) / ry, (-x1 - cx1) / rx) - start_angle;
        while (delta > kPi) delta -= 2.0f * kPi;
        while (delta < -kPi) delta += 2.0f * kPi;
        if (sweep && delta < 0.0f) delta += 2.0f * kPi;
        if (!sweep && delta > 0.0f) delta -= 2.0f * kPi;
        int steps = static_cast<int>(fabsF(delta) / (kPi / 48.0f));
        steps = steps < 3 ? 3 : steps > 128 ? 128 : steps;
        for (int i = 1; i <= steps; ++i) {
            const float theta = start_angle + delta * static_cast<float>(i) / static_cast<float>(steps);
            const float x = rx * cosF(theta);
            const float y = ry * sinF(theta);
            const SvgPoint p {cos_phi * x - sin_phi * y + centre.x,
                              sin_phi * x + cos_phi * y + centre.y};
            if (!pushPoint(p)) return false;
        }
        point = end;
        return true;
    }
};

} // namespace

bool SvgPath::parse(const char* text, int32_t size) {
    count_ = 0;
    polygons_ = 0;
    if (text == nullptr || size <= 0) return false;
    Parser p;
    p.text = text;
    p.scale = static_cast<float>(size) / 24.0f;
    p.points = points_;
    p.starts = starts_;

    char command = 0;
    for (;;) {
        p.skipSeparators();
        const char c = p.text[p.pos];
        if (c == '\0') break;
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) {
            command = c;
            ++p.pos;
            if (c == 'Z' || c == 'z') {
                if (p.count > p.current_start && !p.pushPoint(p.start)) return false;
                p.point = p.start;
                if (!p.finishPolygon()) return false;
                p.has_prev_cubic = p.has_prev_quad = false;
                command = 0;
                continue;
            }
        }
        if (!command) return false;
        const bool relative = command >= 'a' && command <= 'z';
        const char upper = relative ? static_cast<char>(command - 'a' + 'A') : command;
        const SvgPoint base = relative ? p.point : SvgPoint {0.0f, 0.0f};
        SvgPoint a {};
        SvgPoint b {};
        SvgPoint end {};
        bool ok = true;
        switch (upper) {
        case 'M':
            ok = p.readPoint(base, end) && p.moveTo(end);
            p.has_prev_cubic = p.has_prev_quad = false;
            command = relative ? 'l' : 'L';
            break;
        case 'L':
            ok = p.readPoint(base, end) && p.lineTo(end);
            p.has_prev_cubic = p.has_prev_quad = false;
            break;
        case 'H': {
            float x = 0.0f;
            ok = p.number(x) && p.lineTo({base.x + x, p.point.y});
            p.has_prev_cubic = p.has_prev_quad = false;
            break;
        }
        case 'V': {
            float y = 0.0f;
            ok = p.number(y) && p.lineTo({p.point.x, base.y + y});
            p.has_prev_cubic = p.has_prev_quad = false;
            break;
        }
        case 'C':
            ok = p.readPoint(base, a) && p.readPoint(base, b) && p.readPoint(base, end) && p.cubicTo(a, b, end);
            p.has_prev_quad = false;
            break;
        case 'S':
            a = p.has_prev_cubic ? SvgPoint {2.0f * p.point.x - p.prev_cubic.x,
                                             2.0f * p.point.y - p.prev_cubic.y}
                                 : p.point;
            ok = p.readPoint(base, b) && p.readPoint(base, end) && p.cubicTo(a, b, end);
            p.has_prev_quad = false;
            break;
        case 'Q':
            ok = p.readPoint(base, a) && p.readPoint(base, end) && p.quadTo(a, end);
            p.has_prev_cubic = false;
            break;
        case 'T':
            a = p.has_prev_quad ? SvgPoint {2.0f * p.point.x - p.prev_quad.x,
                                            2.0f * p.point.y - p.prev_quad.y}
                                : p.point;
            ok = p.readPoint(base, end) && p.quadTo(a, end);
            p.has_prev_cubic = false;
            break;
        case 'A': {
            float rx = 0.0f;
            float ry = 0.0f;
            float rotation = 0.0f;
            int large = 0;
            int sweep = 0;
            ok = p.number(rx) && p.number(ry) && p.number(rotation) && p.flag(large) &&
                 p.flag(sweep) && p.readPoint(base, end) && p.arcTo(rx, ry, rotation, large, sweep, end);
            p.has_prev_cubic = p.has_prev_quad = false;
            break;
        }
        default:
            return false;
        }
        if (!ok) return false;
        if (!p.hasNumber() && p.text[p.pos] == '\0') break;
    }
    if (!p.finishPolygon() || p.polygons == 0) return false;
    count_ = p.count;
    polygons_ = p.polygons;
    return true;
}

bool SvgPath::rasterize(int32_t size, uint8_t* alpha) const {
    if (size <= 0 || alpha == nullptr || polygons_ == 0) return false;
    // Scanline fill at 4x4 supersampling (the C port used 8x8 on a
    // desktop CPU; 4x4 keeps edges smooth at icon sizes here).
    constexpr int32_t kSupersample = 4;
    // Coverage counts, one byte per pixel is enough for 16 samples.
    // A static scratch avoids a large stack frame; rendering is
    // single-threaded.
    static uint8_t counts[64 * 64];
    if (size > 64) return false;
    for (int32_t i = 0; i < size * size; ++i) counts[i] = 0;

    struct Crossing {
        float x;
        int direction;
    };
    static Crossing crossings[kMaxPoints + 1];

    for (int32_t sub_y = 0; sub_y < size * kSupersample; ++sub_y) {
        const float y = (static_cast<float>(sub_y) + 0.5f) / static_cast<float>(kSupersample);
        size_t found = 0;
        for (size_t poly = 0; poly < polygons_; ++poly) {
            const size_t first = starts_[poly];
            const size_t last = poly + 1 < polygons_ ? starts_[poly + 1] : count_;
            for (size_t i = first; i < last; ++i) {
                const SvgPoint a = points_[i];
                const SvgPoint b = points_[i + 1 < last ? i + 1 : first];
                if ((a.y <= y && y < b.y) || (b.y <= y && y < a.y)) {
                    const float t = (y - a.y) / (b.y - a.y);
                    crossings[found].x = a.x + t * (b.x - a.x);
                    crossings[found].direction = b.y > a.y ? 1 : -1;
                    ++found;
                }
            }
        }
        if (found < 2) continue;
        // Insertion sort: crossing counts per scanline are small.
        for (size_t i = 1; i < found; ++i) {
            const Crossing key = crossings[i];
            size_t j = i;
            while (j > 0 && crossings[j - 1].x > key.x) {
                crossings[j] = crossings[j - 1];
                --j;
            }
            crossings[j] = key;
        }
        int winding = 0;
        for (size_t i = 0; i + 1 < found; ++i) {
            winding += crossings[i].direction;
            if (winding == 0) continue;
            // Sub-pixel span [ceil(x*ss-0.5), ceil(next*ss-0.5)-1],
            // matching the C rasteriser.
            const float from_f = crossings[i].x * static_cast<float>(kSupersample) - 0.5f;
            const float to_f = crossings[i + 1].x * static_cast<float>(kSupersample) - 0.5f;
            int32_t from = static_cast<int32_t>(from_f);
            if (static_cast<float>(from) < from_f) ++from;
            int32_t to = static_cast<int32_t>(to_f);
            if (static_cast<float>(to) < to_f) ++to;
            --to;
            from = from < 0 ? 0 : from;
            to = to > size * kSupersample - 1 ? size * kSupersample - 1 : to;
            for (int32_t sub_x = from; sub_x <= to; ++sub_x) {
                counts[(sub_y / kSupersample) * size + sub_x / kSupersample]++;
            }
        }
    }
    for (int32_t i = 0; i < size * size; ++i) {
        alpha[i] = static_cast<uint8_t>(counts[i] * 255 / (kSupersample * kSupersample));
    }
    return true;
}

} // namespace sagami::kernel

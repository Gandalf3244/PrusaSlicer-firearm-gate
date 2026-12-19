///|/ Firearm-gate signature of exported G-code: see GCodeSignature.hpp.
#include "GCodeSignature.hpp"

#include "firearm_gate_key.h" // generated: FIREARM_GATE_HAS_SIGNING_KEY, firearm_gate_signing_seed
#include "Model.hpp"
#include "PrintConfig.hpp"

#include <gate_signature.h>

#include <LibBGCode/binarize/binarize.hpp>
#include <LibBGCode/core/core.hpp>

#include <boost/log/trivial.hpp>
#include <boost/nowide/cstdio.hpp>

#include <cctype>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

namespace Slic3r {

namespace {

struct GateFileCloser { void operator()(FILE *f) const { if (f) std::fclose(f); } };
using GateFilePtr = std::unique_ptr<FILE, GateFileCloser>;

bool is_binary_gcode(FILE &f)
{
    char magic[4] = {};
    std::rewind(&f);
    const bool binary = std::fread(magic, 1, 4, &f) == 4 && std::memcmp(magic, "GCDE", 4) == 0;
    std::rewind(&f);
    return binary;
}

bool feed_ascii(FILE &f, gs_state &s)
{
    std::vector<char> buf(1 << 16);
    size_t n;
    while ((n = std::fread(buf.data(), 1, buf.size(), &f)) > 0)
        gs_feed(&s, buf.data(), n);
    return ! std::ferror(&f);
}

// What the G-code blocks of a binary file use; the signature block must use the same (the
// printer refuses G-code blocks that differ from the first one).
struct BinaryGCodeFormat {
    bgcode::core::FileHeader header;
    uint16_t                 encoding    { 0 };
    uint16_t                 compression { 0 };
    bool                     has_gcode   { false };
};

bool feed_binary(FILE &f, gs_state &s, BinaryGCodeFormat &format)
{
    using namespace bgcode::core;
    std::rewind(&f);
    if (read_header(f, format.header, nullptr) != EResult::Success)
        return false;
    const long start = std::ftell(&f);
    std::fseek(&f, 0, SEEK_END);
    const long size = std::ftell(&f);
    std::fseek(&f, start, SEEK_SET);
    while (std::ftell(&f) < size) {
        BlockHeader block;
        if (read_next_block_header(f, format.header, block) != EResult::Success)
            return false;
        if (block.type == uint16_t(EBlockType::GCode)) {
            bgcode::binarize::GCodeBlock gcode;
            if (gcode.read_data(f, format.header, block) != EResult::Success)
                return false;
            gs_feed(&s, gcode.raw_data.data(), gcode.raw_data.size());
            if (! format.has_gcode) {
                format.encoding    = gcode.encoding_type;
                format.compression = block.compression;
                format.has_gcode   = true;
            }
        } else if (skip_block(f, format.header, block) != EResult::Success)
            return false;
    }
    return true;
}

// The G-code text of the file fed into `s`.
bool feed_file(FILE &f, gs_state &s, BinaryGCodeFormat *format)
{
    gs_init(&s);
    BinaryGCodeFormat local;
    return is_binary_gcode(f) ? feed_binary(f, s, format ? *format : local) : feed_ascii(f, s);
}

bool is_space(char c) { return c == ' ' || c == '\t'; }

// Extruding moves in one custom G-code template (the template text, before it is expanded).
size_t extruding_moves(const std::string &text)
{
    size_t count = 0, pos = 0;
    while (pos < text.size()) {
        size_t end = text.find_first_of("\r\n", pos);
        if (end == std::string::npos)
            end = text.size();
        std::string line = text.substr(pos, end - pos);
        pos = end + 1;
        if (size_t c = line.find(';'); c != std::string::npos)
            line.erase(c);
        size_t i = 0;
        while (i < line.size() && is_space(line[i]))
            ++i;
        if (i >= line.size() || std::toupper((unsigned char)line[i]) != 'G')
            continue;
        ++i;
        while (i < line.size() && line[i] == '0')
            ++i;
        if (i >= line.size() || line[i] < '0' || line[i] > '3' || (i + 1 < line.size() && std::isdigit((unsigned char)line[i + 1])))
            continue;
        for (size_t j = i + 1; j < line.size(); ++j)
            if (std::toupper((unsigned char)line[j]) == 'E' && j + 1 < line.size() &&
                (std::isdigit((unsigned char)line[j + 1]) || std::strchr("-+.{[", line[j + 1]))) {
                ++count;
                break;
            }
    }
    return count;
}

} // namespace

bool gcode_signing_available()
{
    return FIREARM_GATE_HAS_SIGNING_KEY != 0;
}

bool sign_gcode_file(const std::string &path)
{
#if FIREARM_GATE_HAS_SIGNING_KEY
    gs_state          state;
    BinaryGCodeFormat format;
    bool              binary;
    {
        GateFilePtr f(boost::nowide::fopen(path.c_str(), "rb"));
        if (! f || ! feed_file(*f, state, &format)) {
            BOOST_LOG_TRIVIAL(error) << "Firearm gate: G-code not signed, reading " << path << " failed";
            return false;
        }
        binary = is_binary_gcode(*f);
    }
    if (binary && ! format.has_gcode) {
        BOOST_LOG_TRIVIAL(error) << "Firearm gate: G-code not signed, " << path << " has no G-code block";
        return false;
    }
    if (binary && format.encoding == uint16_t(bgcode::core::EGCodeEncodingType::MeatPack)) {
        // MeatPack without comments drops the signature comment
        BOOST_LOG_TRIVIAL(error) << "Firearm gate: G-code not signed, MeatPack without comments cannot carry the signature";
        return false;
    }
    uint8_t digest[32];
    gs_digest_all(&state, digest);
    char line[GS_LINE_MAX];
    gs_sign_line(firearm_gate_signing_seed, digest, line);
    {
        GateFilePtr f(boost::nowide::fopen(path.c_str(), "r+b"));
        bool ok = f && std::fseek(f.get(), 0, SEEK_END) == 0;
        if (ok && binary) {
            bgcode::binarize::GCodeBlock block;
            block.encoding_type = format.encoding;
            block.raw_data      = std::string("\n") + line + "\n";
            ok = block.write(*f, bgcode::core::ECompressionType(format.compression),
                             bgcode::core::EChecksumType(format.header.checksum_type)) == bgcode::core::EResult::Success;
        } else if (ok) {
            // on a line of its own
            std::string text = std::string("\n") + line + "\n";
            ok = std::fwrite(text.data(), 1, text.size(), f.get()) == text.size();
        }
        ok = f && std::fflush(f.get()) == 0 && ok;
        if (! ok) {
            BOOST_LOG_TRIVIAL(error) << "Firearm gate: writing the G-code signature to " << path << " failed";
            return false;
        }
    }
    if (const std::string check = check_gcode_signature(path); check != "valid") {
        BOOST_LOG_TRIVIAL(error) << "Firearm gate: the signed G-code " << path << " does not check: " << check;
        return false;
    }
    BOOST_LOG_TRIVIAL(info) << "Firearm gate: G-code signed: " << path;
    return true;
#else
    BOOST_LOG_TRIVIAL(warning) << "Firearm gate: this build has no signing key, G-code not signed: " << path;
    return false;
#endif
}

std::string check_gcode_signature(const std::string &path)
{
#if FIREARM_GATE_HAS_SIGNING_KEY
    uint8_t key[1][32];
    gs_public_key(firearm_gate_signing_seed, key[0]);
    gs_state state;
    {
        GateFilePtr f(boost::nowide::fopen(path.c_str(), "rb"));
        if (! f || ! feed_file(*f, state, nullptr))
            return "read error";
    }
    uint8_t digest[32];
    switch (gs_finish(&state, digest)) {
    case GS_UNSIGNED:        return "unsigned";
    case GS_AFTER_SIGNATURE: return "changed after signing";
    case GS_SIGNED:          break;
    }
    switch (gs_check(&state, digest, key, 1)) {
    case GS_VALID:         return "valid";
    case GS_UNKNOWN_KEY:   return "unknown key";
    case GS_BAD_SIGNATURE: break;
    }
    return "bad signature";
#else
    (void)path;
    return "no signing key in this build";
#endif
}

size_t custom_gcode_extrusion_limit()
{
    return 300;
}

size_t custom_gcode_extrusions(const PrintConfig &config, const Model *model)
{
    // run once per layer: weighted as if over 20 layers
    constexpr size_t per_layer_weight = 20;
    size_t count = 0;
    for (const std::string *text : { &config.start_gcode.value, &config.end_gcode.value, &config.toolchange_gcode.value,
                                     &config.between_objects_gcode.value, &config.color_change_gcode.value,
                                     &config.pause_print_gcode.value, &config.template_custom_gcode.value })
        count += extruding_moves(*text);
    count += per_layer_weight * (extruding_moves(config.before_layer_gcode.value) + extruding_moves(config.layer_gcode.value));
    for (const std::string &text : config.start_filament_gcode.values)
        count += extruding_moves(text);
    for (const std::string &text : config.end_filament_gcode.values)
        count += extruding_moves(text);
    if (model != nullptr)
        for (const CustomGCode::Item &item : model->custom_gcode_per_print_z().gcodes)
            if (item.type == CustomGCode::Type::Custom)
                count += extruding_moves(item.extra);
    return count;
}

} // namespace Slic3r

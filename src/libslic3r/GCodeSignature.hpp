///|/ Firearm-gate signature of exported G-code.
///|/
///|/ G-code exported while the firearm gate lets every object on the plate be printed is signed
///|/ (bundled_deps/gate_signature/gate_signature.h): the signature is appended as the last line
///|/ (binary G-code: an extra G-code block). Printers running the firearm-gate firmware refuse
///|/ G-code that is not signed or was changed after signing, on top of their own firearm check.
///|/
///|/ The signing key is compiled in from FIREARM_GATE_SIGNING_KEY_FILE / the
///|/ FIREARM_GATE_SIGNING_KEY environment variable (see src/libslic3r/CMakeLists.txt); a build
///|/ without one exports unsigned G-code.
#ifndef slic3r_GCodeSignature_hpp_
#define slic3r_GCodeSignature_hpp_

#include <string>

namespace Slic3r {

class DynamicPrintConfig;
class Model;
class PrintConfig;

// This build has a signing key.
bool gcode_signing_available();

// Appends the signature to the G-code file at `path` (ASCII or binary) and checks the result.
// Returns false, and logs why, when the file could not be signed.
bool sign_gcode_file(const std::string &path);

// Checks the signature of the G-code file at `path` against this build's key:
// "valid", "unsigned", "changed after signing", "bad signature", "unknown key",
// "no signing key in this build" or "read error".
std::string check_gcode_signature(const std::string &path);

// Extruding moves (G0-G3 with E) written in the custom G-code of `config` and the per-height
// custom G-code of `model`. The firearm check only sees the objects, so G-code typed into these
// fields would be signed without having been checked: past custom_gcode_extrusion_limit()
// moves, slicing is refused.
size_t custom_gcode_extrusions(const PrintConfig &config, const Model *model);
size_t custom_gcode_extrusion_limit();

} // namespace Slic3r

#endif // slic3r_GCodeSignature_hpp_

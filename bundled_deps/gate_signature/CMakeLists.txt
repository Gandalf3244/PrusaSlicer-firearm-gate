# Firearm-gate G-code signature (gate_signature.c, shared with the printer firmware) and
# Monocypher 4.0.2 (CC0 / BSD-2, https://monocypher.org), the crypto it uses.
add_library(gate_signature STATIC
    gate_signature.c
    gate_signature.h
    monocypher.c
    monocypher.h
    monocypher-ed25519.c
    monocypher-ed25519.h
)
target_include_directories(gate_signature PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

/* Firearm-gate G-code signature.
 *
 * The firearm-gate slicer signs the G-code it exports, and the printer refuses G-code that is
 * not signed or was changed after signing. The same file is used by the slicer (signing) and
 * by the printer firmware (checking): keep the copies identical.
 *
 * What is signed: the G-code text as the printer reads it, in a canonical form, so that ASCII
 * and binary G-code (MeatPack, compression) give the same result:
 *   - lines end at '\r' or '\n';
 *   - spaces and tabs are removed everywhere (MeatPack may drop them);
 *   - lines that are then empty are skipped;
 *   - every other line is hashed followed by one '\n'.
 * Hash: BLAKE2b-256. Signature: Ed25519 (RFC 8032) over
 *   "firearm-gate-sig-v1" '\0' digest[32].
 *
 * The signature is the last line of the G-code (in binary G-code, an extra G-code block at
 * the end of the file):
 *   ; firearm_gate_signature = v1 <key id, 8 hex> <signature, 128 hex>
 * and covers every line before it. The key id is the first 4 bytes of the public key.
 * Anything but empty lines after the signature line makes the file "changed after signing".
 *
 * This is a "came through the firearm-gate slicer" check, not proof that the firearm check
 * ran: the signing key ships inside the slicer and can be taken out of it.
 *
 * Crypto: Monocypher 4.0.2 (monocypher.c, optional/monocypher-ed25519.c), CC0 / BSD-2.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "monocypher.h"

#ifdef __cplusplus
extern "C" {
#endif

#define GS_MARKER "firearm_gate_signature"
/* canonical signature line: ";" MARKER "=v1" key id (8 hex) signature (128 hex) */
#define GS_CANON_PREFIX ";" GS_MARKER "=v1"
#define GS_CANON_PREFIX_LEN (sizeof(GS_CANON_PREFIX) - 1)
#define GS_CANON_LINE_LEN (GS_CANON_PREFIX_LEN + 8 + 128)
/* the line as written (any spacing is accepted when reading) */
#define GS_LINE_MAX 200

enum gs_status {
    GS_UNSIGNED = 0,      /* no signature line */
    GS_SIGNED = 1,        /* the last line is a signature line: check it with gs_check */
    GS_AFTER_SIGNATURE = 2 /* a signature line followed by more G-code: changed after signing */
};

enum gs_check_result {
    GS_VALID = 0,
    GS_BAD_SIGNATURE = 1, /* the G-code was changed after signing (or the signature is forged) */
    GS_UNKNOWN_KEY = 2    /* signed with a key this printer does not trust */
};

typedef struct {
    crypto_blake2b_ctx ctx;      /* every line so far */
    crypto_blake2b_ctx ctx_line; /* before the current comment line */
    crypto_blake2b_ctx ctx_sig;  /* before the pending signature line */
    char cur[GS_CANON_LINE_LEN]; /* canonical text of the current comment line (as far as it fits) */
    uint16_t cur_len;
    uint8_t line_has;     /* the current line has a character that is not a space */
    uint8_t line_comment; /* ... and it starts with ';' */
    uint8_t cur_overflow; /* the current comment line is longer than a signature line */
    uint8_t pending;      /* the last non-empty line was a signature line */
    uint8_t after_sig;    /* a signature line was followed by more G-code */
    uint8_t key_id[4];
    uint8_t sig[64];
} gs_state;

void gs_init(gs_state *s);

/* Feeds G-code text: any piece of it, lines separated by '\r' or '\n'. A caller that gets
 * lines without their line break must feed a "\n" after each one. */
void gs_feed(gs_state *s, const char *data, size_t len);

/* Ends the text (an unterminated last line counts). With GS_SIGNED, `digest` receives the
 * digest the signature must match, and gs_key_id / gs_signature what the line said. */
enum gs_status gs_finish(gs_state *s, uint8_t digest[32]);

/* Digest of everything fed (the signing side: call instead of gs_finish). */
void gs_digest_all(gs_state *s, uint8_t digest[32]);

/* Checks the pending signature of a GS_SIGNED state against `digest` and the trusted public
 * keys (n_keys of 32 bytes each). */
enum gs_check_result gs_check(const gs_state *s, const uint8_t digest[32], const uint8_t (*keys)[32], size_t n_keys);

/* Signing side: the public key of a 32-byte secret seed. */
void gs_public_key(const uint8_t seed[32], uint8_t public_key[32]);

/* Signing side: writes the signature line for `digest` (no line break, NUL terminated) into
 * `line` (GS_LINE_MAX bytes). */
void gs_sign_line(const uint8_t seed[32], const uint8_t digest[32], char line[GS_LINE_MAX]);

#ifdef __cplusplus
}
#endif


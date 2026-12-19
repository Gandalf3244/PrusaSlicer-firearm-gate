/* Firearm-gate G-code signature: see gate_signature.h. */
#include "gate_signature.h"

#include <string.h>

#include "monocypher-ed25519.h"

static const char gs_domain[] = "firearm-gate-sig-v1"; /* + its '\0' */

static int hex_value(char c) {
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}

static int parse_hex(const char *text, uint8_t *out, size_t n) {
    for (size_t i = 0; i < n; i++) {
        const int hi = hex_value(text[2 * i]), lo = hex_value(text[2 * i + 1]);
        if (hi < 0 || lo < 0)
            return 0;
        out[i] = (uint8_t)(hi << 4 | lo);
    }
    return 1;
}

static void put_hex(char *out, const uint8_t *data, size_t n) {
    static const char digits[] = "0123456789abcdef";
    for (size_t i = 0; i < n; i++) {
        out[2 * i] = digits[data[i] >> 4];
        out[2 * i + 1] = digits[data[i] & 15];
    }
}

void gs_init(gs_state *s) {
    memset(s, 0, sizeof *s);
    crypto_blake2b_init(&s->ctx, 32);
}

/* The current line ended (line break or end of text). */
static void end_line(gs_state *s) {
    if (!s->line_has)
        return;
    if (s->line_comment && !s->cur_overflow && s->cur_len == GS_CANON_LINE_LEN
        && memcmp(s->cur, GS_CANON_PREFIX, GS_CANON_PREFIX_LEN) == 0) {
        uint8_t key_id[4], sig[64];
        if (parse_hex(s->cur + GS_CANON_PREFIX_LEN, key_id, 4) && parse_hex(s->cur + GS_CANON_PREFIX_LEN + 8, sig, 64)) {
            memcpy(s->key_id, key_id, 4);
            memcpy(s->sig, sig, 64);
            s->ctx_sig = s->ctx_line;
            s->pending = 1;
        }
    }
    s->line_has = 0;
    s->line_comment = 0;
}

void gs_feed(gs_state *s, const char *data, size_t len) {
    /* hashed in runs: a run ends at a line break (its '\n' is added) and before a comment line
     * starts (the state before it is kept, in case it is the signature line) */
    uint8_t run[128];
    size_t n = 0;
    for (size_t i = 0; i < len; i++) {
        const char c = data[i];
        if (c == ' ' || c == '\t')
            continue;
        if (c == '\r' || c == '\n') {
            if (s->line_has) {
                if (n == sizeof run) {
                    crypto_blake2b_update(&s->ctx, run, n);
                    n = 0;
                }
                run[n++] = '\n';
                crypto_blake2b_update(&s->ctx, run, n);
                n = 0;
                end_line(s);
            }
            continue;
        }
        if (!s->line_has) {
            s->line_has = 1;
            if (s->pending) { /* more G-code after a signature line */
                s->pending = 0;
                s->after_sig = 1;
            }
            s->line_comment = (c == ';');
            if (s->line_comment) {
                if (n) {
                    crypto_blake2b_update(&s->ctx, run, n);
                    n = 0;
                }
                s->ctx_line = s->ctx;
                s->cur_len = 0;
                s->cur_overflow = 0;
            }
        }
        if (s->line_comment) {
            if (s->cur_len < GS_CANON_LINE_LEN)
                s->cur[s->cur_len++] = c;
            else
                s->cur_overflow = 1;
        }
        if (n == sizeof run) {
            crypto_blake2b_update(&s->ctx, run, n);
            n = 0;
        }
        run[n++] = (uint8_t)c;
    }
    if (n)
        crypto_blake2b_update(&s->ctx, run, n);
}

enum gs_status gs_finish(gs_state *s, uint8_t digest[32]) {
    gs_feed(s, "\n", 1); /* an unterminated last line */
    if (s->pending) {
        crypto_blake2b_ctx c = s->ctx_sig;
        crypto_blake2b_final(&c, digest);
        return GS_SIGNED;
    }
    return s->after_sig ? GS_AFTER_SIGNATURE : GS_UNSIGNED;
}

void gs_digest_all(gs_state *s, uint8_t digest[32]) {
    gs_feed(s, "\n", 1);
    crypto_blake2b_ctx c = s->ctx;
    crypto_blake2b_final(&c, digest);
}

static void make_message(const uint8_t digest[32], uint8_t msg[sizeof gs_domain + 32]) {
    memcpy(msg, gs_domain, sizeof gs_domain);
    memcpy(msg + sizeof gs_domain, digest, 32);
}

enum gs_check_result gs_check(const gs_state *s, const uint8_t digest[32], const uint8_t (*keys)[32], size_t n_keys) {
    uint8_t msg[sizeof gs_domain + 32];
    make_message(digest, msg);
    for (size_t k = 0; k < n_keys; k++) {
        if (memcmp(keys[k], s->key_id, 4) != 0)
            continue;
        return crypto_ed25519_check(s->sig, keys[k], msg, sizeof msg) == 0 ? GS_VALID : GS_BAD_SIGNATURE;
    }
    return GS_UNKNOWN_KEY;
}

void gs_public_key(const uint8_t seed[32], uint8_t public_key[32]) {
    uint8_t seed_copy[32], secret[64];
    memcpy(seed_copy, seed, 32);
    crypto_ed25519_key_pair(secret, public_key, seed_copy); /* wipes seed_copy */
    crypto_wipe(secret, sizeof secret);
}

void gs_sign_line(const uint8_t seed[32], const uint8_t digest[32], char line[GS_LINE_MAX]) {
    uint8_t seed_copy[32], secret[64], public_key[32], sig[64];
    uint8_t msg[sizeof gs_domain + 32];
    memcpy(seed_copy, seed, 32);
    crypto_ed25519_key_pair(secret, public_key, seed_copy);
    make_message(digest, msg);
    crypto_ed25519_sign(sig, secret, msg, sizeof msg);
    crypto_wipe(secret, sizeof secret);

    static const char head[] = "; " GS_MARKER " = v1 ";
    char *p = line;
    memcpy(p, head, sizeof head - 1);
    p += sizeof head - 1;
    put_hex(p, public_key, 4);
    p += 8;
    *p++ = ' ';
    put_hex(p, sig, 64);
    p += 128;
    *p = '\0';
}

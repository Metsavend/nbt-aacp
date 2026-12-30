// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// AACryptor interface: Copyright (c) 2026 nanaisu - NBT-AAD
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// New backend: bounded memory BIOs, TLS 1.2, the phone's certificate is logged but accepted whatever it is.
// No embedded keys and no system TLS library replacement.
#include "aa_cryptor.hpp"
#include <mbedtls/ssl.h>
#include <mbedtls/entropy.h>
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/error.h>
#include <mbedtls/sha256.h>
#include <mbedtls/x509_crt.h>
#include <psa/crypto.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <string>

namespace nbt {
static const size_t kQueueLimit = 256 * 1024;

/* Every phone is offered ChaCha20-Poly1305 alone. With AES in the list the phone takes AES, which this processor has no
 * instructions for: 27.5 % of a CPU thread for this program against 20.5 % with ChaCha20 on the same roads (BainHAMMER, #408).
 * A phone that does not take it gets Mbed TLS's own list, and that is remembered for each phone:
 *   aa-chacha20-phones (flash)   "<phone> <state>" lines, the last changed at the end. State x: it refused, never again.
 *                                1: a try had no end, the usual list until a handshake with it has one. 2: that was so,
 *                                ChaCha20 alone once more, and x if that has no end either. A phone that takes it has no
 *                                line, so an ordinary connection writes nothing here.
 *   nbt-aa-chacha20-try (RAM)    the phone whose try is under way. Still there at the next connection: that try had no end.
 *                                The cable, the Wi-Fi or our own restart can do that too, hence the second try.
 * aa-chacha20-off (an empty file): the usual list for all, nothing read or written.
 * The host tests have places of their own; those whose phone only knows AES want an aa-chacha20-off there. */
#ifndef AA_CHACHA_DIR
#define AA_CHACHA_DIR "/var/opt/hmi/data/rw/NbtAndroidAutoRT"
#define AA_CHACHA_TRY "/fs/ram3/nbt-aa-chacha20-try"
#endif
#define AA_CHACHA_PHONES AA_CHACHA_DIR "/aa-chacha20-phones"
static const int kChachaOnly[] = { MBEDTLS_TLS_ECDHE_RSA_WITH_CHACHA20_POLY1305_SHA256,
                                   MBEDTLS_TLS_ECDHE_ECDSA_WITH_CHACHA20_POLY1305_SHA256,
                                   MBEDTLS_TLS_DHE_RSA_WITH_CHACHA20_POLY1305_SHA256, 0 };
static const char kHex[] = "0123456789abcdef";
static const size_t kId = 16, kLine = kId + 3, kPhones = 16;

/* the phone as the files name it: a hash, as its serial number or Bluetooth address (NBT_AA_PHONE_KEY, native_service; one
 * entry for all phones without) is nobody else's business when the files are passed on */
static std::string phoneId() {
    const char* key = getenv("NBT_AA_PHONE_KEY");
    unsigned char digest[32] = { 0 };
    std::string id;
    if (!key) key = "";
    if (mbedtls_sha256(reinterpret_cast<const unsigned char*>(key), strlen(key), digest, 0) != 0)
        memset(digest, 0, sizeof(digest));
    for (size_t i = 0; i < kId; ++i) id += kHex[digest[i / 2] >> (i % 2 ? 0 : 4) & 15];
    return id;
}
/* aa-chacha20-phones; nothing when any of it is not as phoneSet writes it */
static std::string phonesRead() {
    char b[kPhones * kLine + 1];
    FILE* f = fopen(AA_CHACHA_PHONES, "rb");
    if (!f) return "";
    const size_t n = fread(b, 1, sizeof(b), f);
    fclose(f);
    for (size_t i = 0; i < n; ++i) {
        const size_t at = i % kLine;
        if (!b[i] || !strchr(at < kId ? kHex : at == kId ? " " : at == kId + 1 ? "x12" : "\n", b[i])) return "";
    }
    return n % kLine ? "" : std::string(b, n);
}
static char phoneState(const std::string& phone) {   // 0: nothing remembered
    const std::string all = phonesRead();
    const size_t at = all.find(phone);
    return at == std::string::npos ? 0 : all[at + kId + 1];
}
static bool phoneSet(const std::string& phone, char state) {
    std::string all = phonesRead();
    const size_t at = all.find(phone);
    if (state == (at == std::string::npos ? 0 : all[at + kId + 1])) return true;   // the flash is left alone
    if (at != std::string::npos) all.erase(at, kLine);
    if (state) all += phone + ' ' + state + '\n';
    if (all.size() > kPhones * kLine) all.erase(0, kLine);
    FILE* f = fopen(AA_CHACHA_PHONES ".tmp", "wb");
    bool ok = f && fwrite(all.data(), 1, all.size(), f) == all.size();
    if (f && fclose(f) != 0) ok = false;
    if (ok && rename(AA_CHACHA_PHONES ".tmp", AA_CHACHA_PHONES) == 0) return true;
    printf("[TLS] aa-chacha20-phones not written: %s\n", strerror(errno));
    unlink(AA_CHACHA_PHONES ".tmp");
    return false;
}
static long long nowMs() {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return static_cast<long long>(t.tv_sec) * 1000 + t.tv_nsec / 1000000;
}

struct AACryptor::State {
    mbedtls_ssl_context ssl;
    mbedtls_ssl_config config;
    mbedtls_x509_crt cert, ca;
    mbedtls_pk_context key;
    mbedtls_entropy_context entropy;
    mbedtls_ctr_drbg_context rng;
    std::vector<uint8_t> input, output;
    size_t consumed;
    bool complete, failed;
    bool pinned, anyLeaf;
    bool counter;   // recordsCarryCounter(), set once when the handshake ends
    std::string phone;
    char remembered;          // the phone's state in aa-chacha20-phones
    bool trying;              // ChaCha20 alone is offered and the handshake is not over
    long long since;
    uint8_t firstAnswer;      // the type of the phone's first TLS record, 0 = none yet
    unsigned char peer_digest[32];
    State() : consumed(0), complete(false), failed(false), pinned(false), anyLeaf(false), counter(false),
              remembered(0), trying(false), since(0), firstAnswer(0) {
        mbedtls_ssl_init(&ssl); mbedtls_ssl_config_init(&config);
        mbedtls_x509_crt_init(&cert); mbedtls_x509_crt_init(&ca);
        mbedtls_pk_init(&key); mbedtls_entropy_init(&entropy);
        mbedtls_ctr_drbg_init(&rng);
    }
    static int verify(void* context, mbedtls_x509_crt* cert, int depth, uint32_t* flags) {
        State* s = static_cast<State*>(context);
        {   // diagnostics (car 2026-11-07: "Certificate verification failed" with a phone that worked before)
            char subj[160] = "", iss[160] = "";
            mbedtls_x509_dn_gets(subj, sizeof(subj), &cert->subject);
            mbedtls_x509_dn_gets(iss, sizeof(iss), &cert->issuer);
            printf("[TLS] depth %d flags 0x%x subject '%s' issuer '%s' valid %04d-%02d-%02d %02d:%02d .. %04d-%02d-%02d %02d:%02d\n",
                   depth, (unsigned)*flags, subj, iss, cert->valid_from.year, cert->valid_from.mon, cert->valid_from.day,
                   cert->valid_from.hour, cert->valid_from.min, cert->valid_to.year, cert->valid_to.mon, cert->valid_to.day,
                   cert->valid_to.hour, cert->valid_to.min);
        }
        if (depth == 0 && s->pinned && !s->anyLeaf) {
            unsigned char digest[32];
            if (mbedtls_sha256(cert->raw.p, cert->raw.len, digest, 0) != 0 ||
                memcmp(digest, s->peer_digest, sizeof(digest)) != 0)
                *flags |= MBEDTLS_X509_BADCERT_OTHER;
        }
        /* Any phone certificate is accepted (2026-11-24): a wireless Android Auto adapter (18d1:4ee1 "CarPlayBox")
         * sends 'O=CarService, OU=53', expired 2022-08-24, and the session ended with "Certificate verification
         * failed" (flags 0x1). Certificates expire, phones and adapters keep old ones; the car has to keep working. */
        if (*flags) {
            printf("[TLS] depth %d: not verified (flags 0x%x), accepted\n", depth, (unsigned)*flags);
            *flags = 0;
        }
        return 0;
    }
    ~State() {
        mbedtls_ssl_free(&ssl); mbedtls_ssl_config_free(&config);
        mbedtls_x509_crt_free(&cert); mbedtls_x509_crt_free(&ca);
        mbedtls_pk_free(&key); mbedtls_ctr_drbg_free(&rng);
        mbedtls_entropy_free(&entropy);
    }
    void offer() {   // before the ClientHello is made
        if (access(AA_CHACHA_DIR "/aa-chacha20-off", F_OK) == 0) {
            printf("[TLS] offering the usual ciphers: aa-chacha20-off\n");
            return;
        }
        phone = phoneId();
        remembered = phoneState(phone);
        char last[kId + 1] = "";
        FILE* f = fopen(AA_CHACHA_TRY, "r");
        if (f) {
            if (!fgets(last, sizeof(last), f)) last[0] = 0;
            fclose(f);
        }
        if (strspn(last, kHex) == kId) {   // the last try had no end; it may have been another phone's
            const char before = phoneState(last), state = before == 'x' || before == '2' ? 'x' : '1';
            if (phoneSet(last, state)) unlink(AA_CHACHA_TRY);   // else it stays: the usual list until a restart at least
            if (phone == last) remembered = state;
        }
        if (remembered == 'x' || remembered == '1') {
            printf("[TLS] offering the usual ciphers%s\n", remembered == 'x' ? ": this phone does not take ChaCha20 alone"
                   : " this once: the last handshake with ChaCha20 alone had no end");
            return;
        }
        f = fopen(AA_CHACHA_TRY, "w");
        bool ok = f && fputs(phone.c_str(), f) >= 0;
        if (f && fclose(f) != 0) ok = false;
        if (!ok) {   // RAM disk full: a phone that hangs up would be tried again and again
            printf("[TLS] offering the usual ciphers: " AA_CHACHA_TRY " not written\n");
            return;
        }
        printf("[TLS] offering ChaCha20-Poly1305 alone%s\n", remembered ? " once more" : "");
        mbedtls_ssl_conf_ciphersuites(&config, kChachaOnly);
        trying = true;
        since = nowMs();
    }
    void completed() {
        if (trying) {
            trying = false;
            phoneSet(phone, 0);
            unlink(AA_CHACHA_TRY);
        } else if (remembered == '1')
            phoneSet(phone, '2');
    }
    void checkRefusal(int rc) {
        // an alert in place of a ServerHello: no cipher in common. A close_notify is no fatal one: the phone hangs up
        if (!trying || firstAnswer != MBEDTLS_SSL_MSG_ALERT || rc != MBEDTLS_ERR_SSL_FATAL_ALERT_MESSAGE) return;
        printf("[TLS] this phone refuses ChaCha20 alone: the usual ciphers from its next connection on\n");
        if (phoneSet(phone, 'x')) unlink(AA_CHACHA_TRY);
    }
    static int send(void* context, const unsigned char* data, size_t n) {
        State* s = static_cast<State*>(context);
        if (n > kQueueLimit - s->output.size()) return MBEDTLS_ERR_SSL_ALLOC_FAILED;
        s->output.insert(s->output.end(), data, data + n);
        return static_cast<int>(n);
    }
    static int receive(void* context, unsigned char* data, size_t n) {
        State* s = static_cast<State*>(context);
        size_t available = s->input.size() - s->consumed;
        if (!available) return MBEDTLS_ERR_SSL_WANT_READ;
        if (n > available) n = available;
        memcpy(data, &s->input[s->consumed], n);
        s->consumed += n;
        return static_cast<int>(n);
    }
};

AACryptor::AACryptor() : state_(NULL) { error_[0] = 0; }
AACryptor::~AACryptor() { cleanup(); }
void AACryptor::cleanup() { delete state_; state_ = NULL; }
bool AACryptor::failure(const char* operation, int code) {
    char detail[128];
    mbedtls_strerror(code, detail, sizeof(detail));
    snprintf(error_, sizeof(error_), "%s: %d %s", operation, code, detail);
    if (state_) { state_->failed = true; state_->complete = false; }
    return false;
}

bool AACryptor::init() {
    cleanup(); error_[0] = 0;
    const char* cert = getenv("NBT_AA_TLS_CERT");
    const char* key = getenv("NBT_AA_TLS_KEY");
    const char* ca = getenv("NBT_AA_TLS_CA");
    const char* peer = getenv("NBT_AA_TLS_PEER");
    if (!cert || !*cert || !key || !*key || !ca || !*ca || !peer || !*peer) {
        snprintf(error_, sizeof(error_), "NBT_AA_TLS_CERT/KEY/CA/PEER are required (no fallback identity)");
        return false;
    }
    state_ = new State;
    /* "chain": any phone whose certificate chains to NBT_AA_TLS_CA (the Android Auto root), with validity and usage
     * checks, but without a per-app leaf pin, so other phones and Android Auto app updates keep working. */
    const bool chainOnly = !strcmp(peer, "chain");
    if (chainOnly) state_->pinned = true;   /* same TLS setup as a pin (no DNS name), the callback skips the digest */
    if (chainOnly) state_->anyLeaf = true;
    else if (!strncmp(peer, "sha256:", 7)) {
        if (strlen(peer + 7) != 64) return failure("peer fingerprint length", MBEDTLS_ERR_SSL_BAD_INPUT_DATA);
        for (unsigned i = 0; i < 32; ++i) {
            unsigned value = 0;
            for (unsigned j = 0; j < 2; ++j) {
                char c = peer[7 + i*2 + j];
                unsigned digit;
                if (c >= '0' && c <= '9') digit = c-'0';
                else if (c >= 'a' && c <= 'f') digit = c-'a'+10;
                else if (c >= 'A' && c <= 'F') digit = c-'A'+10;
                else return failure("peer fingerprint encoding", MBEDTLS_ERR_SSL_BAD_INPUT_DATA);
                value = value*16 + digit;
            }
            state_->peer_digest[i] = value;
        }
        state_->pinned = true;
    }
    int rc = static_cast<int>(psa_crypto_init());
    if (rc) return failure("PSA init", rc);
    static const unsigned char seedLabel[] = "NBT QNX AA TLS";
    rc = mbedtls_ctr_drbg_seed(&state_->rng, mbedtls_entropy_func, &state_->entropy,
                               seedLabel, sizeof(seedLabel) - 1);
    if (rc) return failure("OS entropy", rc);
    rc = mbedtls_x509_crt_parse_file(&state_->cert, cert);
    if (rc) return failure("own certificate", rc);
    rc = mbedtls_pk_parse_keyfile(&state_->key, key, NULL, mbedtls_ctr_drbg_random, &state_->rng);
    if (rc) return failure("own key", rc);
    rc = mbedtls_pk_check_pair(&state_->cert.pk, &state_->key, mbedtls_ctr_drbg_random, &state_->rng);
    if (rc) return failure("own certificate/key match", rc);
    rc = mbedtls_x509_crt_parse_file(&state_->ca, ca);
    if (rc) return failure("trust chain", rc);
    rc = mbedtls_ssl_config_defaults(&state_->config, MBEDTLS_SSL_IS_CLIENT,
                                    MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT);
    if (rc) return failure("TLS defaults", rc);
    mbedtls_ssl_conf_min_tls_version(&state_->config, MBEDTLS_SSL_VERSION_TLS1_2);
    mbedtls_ssl_conf_max_tls_version(&state_->config, MBEDTLS_SSL_VERSION_TLS1_2);
    /* Prefer ChaCha20-Poly1305 (5-10x faster than AES-GCM on 2012 Atom without AES-NI),
     * with standard AES-GCM (accelerated via MBEDTLS_GCM_LARGE_TABLE) and CBC fallbacks. */
    static const int kCiphersuites[] = {
        MBEDTLS_TLS_ECDHE_ECDSA_WITH_CHACHA20_POLY1305_SHA256,
        MBEDTLS_TLS_ECDHE_RSA_WITH_CHACHA20_POLY1305_SHA256,
        MBEDTLS_TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256,
        MBEDTLS_TLS_ECDHE_RSA_WITH_AES_128_GCM_SHA256,
        MBEDTLS_TLS_ECDHE_ECDSA_WITH_AES_256_GCM_SHA384,
        MBEDTLS_TLS_ECDHE_RSA_WITH_AES_256_GCM_SHA384,
        MBEDTLS_TLS_RSA_WITH_AES_128_GCM_SHA256,
        MBEDTLS_TLS_RSA_WITH_AES_256_GCM_SHA384,
        MBEDTLS_TLS_ECDHE_RSA_WITH_AES_128_CBC_SHA256,
        MBEDTLS_TLS_ECDHE_RSA_WITH_AES_128_CBC_SHA,
        0
    };
    mbedtls_ssl_conf_ciphersuites(&state_->config, kCiphersuites);
    mbedtls_ssl_conf_authmode(&state_->config, MBEDTLS_SSL_VERIFY_OPTIONAL);   /* any certificate: see verify() */
    mbedtls_ssl_conf_verify(&state_->config, State::verify, state_);
    mbedtls_ssl_conf_rng(&state_->config, mbedtls_ctr_drbg_random, &state_->rng);
    mbedtls_ssl_conf_ca_chain(&state_->config, &state_->ca, NULL);
    rc = mbedtls_ssl_conf_own_cert(&state_->config, &state_->cert, &state_->key);
    if (rc) return failure("own TLS identity", rc);
    rc = mbedtls_ssl_setup(&state_->ssl, &state_->config);
    if (rc) return failure("TLS setup", rc);
    /* Explicit NULL is required by Mbed TLS 3.6 for non-DNS identities.
     * The verification callback enforces the configured leaf fingerprint. */
    rc = mbedtls_ssl_set_hostname(&state_->ssl, state_->pinned ? NULL : peer);
    if (rc) return failure("peer name", rc);
    mbedtls_ssl_set_bio(&state_->ssl, state_, State::send, State::receive, NULL);
    return true;
}

bool AACryptor::isHandshakeComplete() const { return state_ && state_->complete && !state_->failed; }
bool AACryptor::recordsCarryCounter() const { return state_ && state_->counter; }
int AACryptor::chachaTryMs() const {
    return state_ && state_->trying ? static_cast<int>(nowMs() - state_->since) : -1;
}
size_t AACryptor::pendingOut() const { return state_ ? state_->output.size() : 0; }
bool AACryptor::feed(const uint8_t* data, size_t n) {
    if (!state_ || state_->failed || (!data && n)) return false;
    if (n > kQueueLimit - (state_->input.size() - state_->consumed))
        return failure("input limit", MBEDTLS_ERR_SSL_ALLOC_FAILED);
    if (state_->consumed) {
        state_->input.erase(state_->input.begin(), state_->input.begin() + state_->consumed);
        state_->consumed = 0;
    }
    if (n) state_->input.insert(state_->input.end(), data, data + n);
    return true;
}
bool AACryptor::handshake(std::vector<uint8_t>& out) {
    out.clear();
    if (!state_ || state_->failed || state_->complete) return false;
    int rc = mbedtls_ssl_handshake(&state_->ssl);
    out.swap(state_->output);
    if (rc == 0) {
        const uint32_t result = mbedtls_ssl_get_verify_result(&state_->ssl);
        if (result)
            printf("[TLS] phone certificate not verified (0x%x), accepted\n", (unsigned)result);
        const char* suite = mbedtls_ssl_get_ciphersuite(&state_->ssl);
        state_->counter = suite && (strstr(suite, "-GCM-") || strstr(suite, "-CCM"));
        printf("[TLS] cipher %s\n", suite ? suite : "unknown");
        state_->completed();
        state_->complete = true;
        return true;
    }
    if (rc == MBEDTLS_ERR_SSL_WANT_READ) return true;
    state_->checkRefusal(rc);
    return failure("TLS handshake", rc);
}
bool AACryptor::startHandshake(std::vector<uint8_t>& out) {
    if (state_) state_->offer();
    return handshake(out);
}
bool AACryptor::processHandshakeData(const uint8_t* data, size_t n, std::vector<uint8_t>& out) {
    out.clear();
    if (state_ && data && n && !state_->firstAnswer) state_->firstAnswer = data[0];
    return feed(data, n) && handshake(out);
}
bool AACryptor::encrypt(const uint8_t* data, size_t n, std::vector<uint8_t>& out) {
    out.clear();
    if (!isHandshakeComplete() || !data || !n || n > 16384) return false;
    int rc = mbedtls_ssl_write(&state_->ssl, data, n);
    if (rc != static_cast<int>(n)) return failure("TLS write", rc);
    out.swap(state_->output);
    return !out.empty();
}
bool AACryptor::decrypt(const uint8_t* data, size_t n, std::vector<uint8_t>& out) {
    out.clear();
    if (!isHandshakeComplete() || !feed(data, n)) return false;
    unsigned char buffer[16384];
    for (;;) {
        int rc = mbedtls_ssl_read(&state_->ssl, buffer, sizeof(buffer));
        if (rc == MBEDTLS_ERR_SSL_WANT_READ) break;
        if (rc <= 0 || static_cast<size_t>(rc) > kQueueLimit - out.size()) {
            out.clear();
            return failure("TLS read", rc ? rc : MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY);
        }
        out.insert(out.end(), buffer, buffer + rc);
    }
    return !out.empty();
}
}

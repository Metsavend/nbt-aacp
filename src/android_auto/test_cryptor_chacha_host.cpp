// Host test of "ChaCha20 alone first" in aa_cryptor_mbedtls.cpp: the head unit's TLS client, AACryptor, against phones made with
// Mbed TLS (the TLS server, as in Android Auto). SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
//
// Build and run on a PC (Linux, not as root, Mbed TLS 3.6.7 built with "make lib" in $M, openssl for a certificate):
//   openssl req -x509 -newkey rsa:2048 -nodes -subj /CN=test -days 30 -keyout /tmp/tk.pem -out /tmp/tc.pem
//   mkdir -p /tmp/tch/flash /tmp/tch/ram
//   g++ -std=gnu++98 -Wall -Wextra -Isrc/android_auto -I$M/include '-DAA_CHACHA_DIR="/tmp/tch/flash"'
//       '-DAA_CHACHA_TRY="/tmp/tch/ram/try"' src/android_auto/test_cryptor_chacha_host.cpp $M/library/libmbedtls.a
//       $M/library/libmbedx509.a $M/library/libmbedcrypto.a -o /tmp/tch/test && /tmp/tch/test /tmp/tc.pem /tmp/tk.pem
#include <mbedtls/ssl.h>
#include <mbedtls/entropy.h>
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/error.h>
#include <mbedtls/sha256.h>
#include <psa/crypto.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <string>
#include <vector>

static std::string logged, everLogged;   // of the connection, of all of them
static int logLine(const char* format, ...) {
    char line[512];
    va_list args;
    va_start(args, format);
    vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    logged += line;
    everLogged += line;
    return 0;
}
#define printf logLine
#include "aa_cryptor_mbedtls.cpp"
#undef printf

static int checks, failed;
static void check(const char* what, bool ok) {
    ++checks;
    if (!ok) { ++failed; printf("FAIL %s\n", what); }
}
static bool there(const char* path) { return access(path, F_OK) == 0; }
static const char* const kFile = AA_CHACHA_PHONES;
static const char* const kOff = AA_CHACHA_DIR "/aa-chacha20-off";
static const char* const kTry = AA_CHACHA_TRY;
static void put(const char* path, const std::string& text) {
    FILE* f = fopen(path, "wb");
    if (f) { fwrite(text.data(), 1, text.size(), f); fclose(f); }
}
static std::string get(const char* path) {
    char b[4096];
    FILE* f = fopen(path, "rb");
    const size_t n = f ? fread(b, 1, sizeof(b), f) : 0;
    if (f) fclose(f);
    return std::string(b, n);
}
static bool said(const char* text) { return logged.find(text) != std::string::npos; }
static void restart() { unlink(kTry); }   // the RAM is empty
static void fresh() { unlink(kTry); unlink(kFile); unlink(kOff); }
// the flash file was written again: a new inode (tmp + rename) or a new time
struct Untouched {
    struct stat was;
    Untouched() { if (stat(kFile, &was)) memset(&was, 0, sizeof(was)); }
    bool still() const {
        struct stat now;
        if (stat(kFile, &now)) memset(&now, 0, sizeof(now));
        return now.st_ino == was.st_ino && now.st_mtim.tv_sec == was.st_mtim.tv_sec &&
               now.st_mtim.tv_nsec == was.st_mtim.tv_nsec && !there(AA_CHACHA_PHONES ".tmp");
    }
};

typedef std::vector<uint8_t> Bytes;
static const int kOld[] = { MBEDTLS_TLS_ECDHE_RSA_WITH_AES_128_GCM_SHA256, 0 };   // no ChaCha20
static const int kAesFirst[] = { MBEDTLS_TLS_ECDHE_RSA_WITH_AES_128_GCM_SHA256,
                                 MBEDTLS_TLS_ECDHE_RSA_WITH_CHACHA20_POLY1305_SHA256, 0 };
enum How { Answers, Silent, SaysBye, StopsHalfway, AlertHalfway, AlertInPieces };

struct Phone {
    mbedtls_ssl_context ssl; mbedtls_ssl_config config; mbedtls_x509_crt cert; mbedtls_pk_context key;
    mbedtls_entropy_context entropy; mbedtls_ctr_drbg_context rng;
    Bytes in, out;
    static int send(void* c, const unsigned char* d, size_t n) {
        Phone* p = static_cast<Phone*>(c); p->out.insert(p->out.end(), d, d + n); return static_cast<int>(n);
    }
    static int receive(void* c, unsigned char* d, size_t n) {
        Phone* p = static_cast<Phone*>(c);
        if (p->in.empty()) return MBEDTLS_ERR_SSL_WANT_READ;
        if (n > p->in.size()) n = p->in.size();
        memcpy(d, &p->in[0], n); p->in.erase(p->in.begin(), p->in.begin() + n); return static_cast<int>(n);
    }
    Phone(const char* certFile, const char* keyFile, const int* suites) {
        mbedtls_ssl_init(&ssl); mbedtls_ssl_config_init(&config); mbedtls_x509_crt_init(&cert); mbedtls_pk_init(&key);
        mbedtls_entropy_init(&entropy); mbedtls_ctr_drbg_init(&rng);
        int rc = psa_crypto_init();
        rc |= mbedtls_ctr_drbg_seed(&rng, mbedtls_entropy_func, &entropy, NULL, 0);
        rc |= mbedtls_x509_crt_parse_file(&cert, certFile);
        rc |= mbedtls_pk_parse_keyfile(&key, keyFile, NULL, mbedtls_ctr_drbg_random, &rng);
        rc |= mbedtls_ssl_config_defaults(&config, MBEDTLS_SSL_IS_SERVER, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT);
        mbedtls_ssl_conf_rng(&config, mbedtls_ctr_drbg_random, &rng);
        mbedtls_ssl_conf_ciphersuites(&config, suites);
        mbedtls_ssl_conf_preference_order(&config, MBEDTLS_SSL_SRV_CIPHERSUITE_ORDER_SERVER);   // the phone's own order
        rc |= mbedtls_ssl_conf_own_cert(&config, &cert, &key);
        rc |= mbedtls_ssl_setup(&ssl, &config);
        mbedtls_ssl_set_bio(&ssl, this, send, receive, NULL);
        check("the pretend phone is set up", rc == 0);
    }
    ~Phone() {
        mbedtls_ssl_free(&ssl); mbedtls_ssl_config_free(&config); mbedtls_x509_crt_free(&cert); mbedtls_pk_free(&key);
        mbedtls_ctr_drbg_free(&rng); mbedtls_entropy_free(&entropy);
    }
};

static const char *certFile, *keyFile;
static std::vector<unsigned> offered;   // the ciphers in the last ClientHello

static void readHello(const Bytes& hello) {
    offered.clear();
    size_t at = 5 + 4 + 2 + 32;   // record header, handshake header, version, random
    if (hello.size() <= at) return;
    at += 1 + hello[at];
    if (hello.size() < at + 2) return;
    const size_t n = hello[at] * 256 + hello[at + 1];
    for (size_t i = at + 2; i + 1 < at + 2 + n && i + 1 < hello.size(); i += 2) offered.push_back(hello[i] * 256 + hello[i + 1]);
}
static bool offeredAlone() {   // the three, and TLS's own renegotiation mark
    return offered.size() == 4 && offered[0] == 0xCCA8 && offered[1] == 0xCCA9 && offered[2] == 0xCCAA && offered[3] == 0x00FF;
}
static bool offeredUsual() { return offered.size() > 20; }

// one connection of the phone called name (NULL: not known); the cipher agreed on, "" when there was none
static std::string connect(const char* name, const int* suites, How how = Answers) {
    if (name) setenv("NBT_AA_PHONE_KEY", name, 1);
    else unsetenv("NBT_AA_PHONE_KEY");
    nbt::AACryptor unit;
    Phone phone(certFile, keyFile, suites);
    Bytes out;
    logged.clear();
    check("the unit's side is set up", unit.init() && unit.chachaTryMs() == -1);
    if (!unit.startHandshake(out)) return "";
    readHello(out);
    const bool alone = offeredAlone();
    check("the try's clock runs with ChaCha20 alone only", alone == (unit.chachaTryMs() >= 0));
    check("... and its mark is there", !alone || get(kTry).size() == 16);
    if (how == Silent) return "";
    if (how == SaysBye) {
        static const uint8_t bye[] = { 21, 3, 3, 0, 2, MBEDTLS_SSL_ALERT_LEVEL_WARNING, MBEDTLS_SSL_ALERT_MSG_CLOSE_NOTIFY };
        check("a close_notify ends it", !unit.processHandshakeData(bye, sizeof(bye), out));
        return "";
    }
    bool phoneDone = false;
    for (int i = 0; i < 20 && !(phoneDone && unit.isHandshakeComplete()); ++i) {
        phone.in.insert(phone.in.end(), out.begin(), out.end());
        const int rc = phoneDone ? 0 : mbedtls_ssl_handshake(&phone.ssl);
        if (rc == 0) phoneDone = true;
        const Bytes reply = phone.out;
        phone.out.clear();
        for (size_t at = 0, n; at < reply.size() && !unit.isHandshakeComplete(); at += n) {
            Bytes more;
            n = how == AlertInPieces ? 1 : reply.size();
            const bool ok = unit.processHandshakeData(&reply[at], n, more);
            if (!at) out.clear();
            out.insert(out.end(), more.begin(), more.end());
            if (!ok) {
                check("the clock runs on when a try fails", alone == (unit.chachaTryMs() >= 0));
                return "";
            }
        }
        if (how == StopsHalfway) return "";
        if (how == AlertHalfway) {   // it took the cipher and then does not like something else
            static const uint8_t alert[] = { 21, 3, 3, 0, 2, MBEDTLS_SSL_ALERT_LEVEL_FATAL, MBEDTLS_SSL_ALERT_MSG_BAD_CERT };
            check("an alert ends it", !unit.processHandshakeData(alert, sizeof(alert), out));
            return "";
        }
        if (rc != 0 && rc != MBEDTLS_ERR_SSL_WANT_READ) return "";
    }
    if (!phoneDone || !unit.isHandshakeComplete()) return "";
    check("no try is under way any more", unit.chachaTryMs() == -1);
    for (size_t n = 1; n <= 16384; n = n * 4 + 3) {   // data both ways, up to a whole record
        Bytes plain(n), wire, back;
        for (size_t i = 0; i < n; ++i) plain[i] = static_cast<uint8_t>(i * 7 + n);
        check("the phone's record is sent", mbedtls_ssl_write(&phone.ssl, &plain[0], n) == static_cast<int>(n));
        wire = phone.out; phone.out.clear();
        check("the unit reads the phone's data", unit.decrypt(&wire[0], wire.size(), back) && back == plain);
        check("the unit's record is sent", unit.encrypt(&plain[0], n, wire));
        phone.in.insert(phone.in.end(), wire.begin(), wire.end());
        Bytes got(n);
        check("the phone reads the unit's data", mbedtls_ssl_read(&phone.ssl, &got[0], n) == static_cast<int>(n) && got == plain);
    }
    const std::string cipher = mbedtls_ssl_get_ciphersuite(&phone.ssl);
    check("the log names the cipher", said(("[TLS] cipher " + cipher + "\n").c_str()));
    return cipher;
}

static const std::string aes = "TLS-ECDHE-RSA-WITH-AES-128-GCM-SHA256", chacha = "TLS-ECDHE-RSA-WITH-CHACHA20-POLY1305-SHA256";

static void ordinaryPhone() {
    fresh();
    for (int i = 0; i < 3; ++i) {
        check("ChaCha20 although the phone would rather have AES", connect("A", kAesFirst) == chacha && offeredAlone());
        check("... the log says so", said("[TLS] offering ChaCha20-Poly1305 alone\n"));
        check("... nothing on flash, nothing left in RAM", !there(kFile) && !there(kTry));
    }
    connect("B", kOld);   // now there is a file, with another phone in it
    const Untouched file;
    for (int i = 0; i < 3; ++i) check("ChaCha20 again", connect("A", kAesFirst) == chacha && !there(kTry));
    check("the flash file is not written again", there(kFile) && file.still());
}
static void refusingPhone(How how) {
    fresh();
    check("a phone without ChaCha20 refuses", connect("B", kOld, how).empty() && offeredAlone());
    check("... the log says so", said("[TLS] this phone refuses ChaCha20 alone"));
    check("... and it is kept at once", get(kFile).size() == 19 && get(kFile)[17] == 'x' && !there(kTry));
    const Untouched file;
    for (int i = 0; i < 4; ++i) {
        check("AES from then on, also after restarts", connect("B", kOld) == aes && offeredUsual());
        check("... the log says why", said("[TLS] offering the usual ciphers: this phone does not take ChaCha20 alone\n"));
        restart();
    }
    check("... and not written again", file.still());
}
// how: a way to end that is no refusal
static void noEnd(How how) {
    fresh();
    check("no end of the handshake", connect("A", kAesFirst, how).empty() && offeredAlone() && there(kTry) && !there(kFile));
    check("... the next one: the usual ciphers", connect("A", kAesFirst) == aes && offeredUsual());
    check("... the log says why", said("[TLS] offering the usual ciphers this once: the last handshake with ChaCha20 alone had no end\n"));
    check("... kept over a restart", there(kFile) && !there(kTry));
    restart();
    check("... the one after it: ChaCha20 alone once more", connect("A", kAesFirst) == chacha && offeredAlone());
    check("... the log says so", said("[TLS] offering ChaCha20-Poly1305 alone once more\n"));
    check("... it took it: all forgotten", get(kFile).empty() && !there(kTry));

    connect("A", kAesFirst, how);
    check("no end, later again: counted from the start", connect("A", kAesFirst) == aes && connect("A", kAesFirst) == chacha);

    connect("A", kAesFirst, how);
    connect("A", kAesFirst, Silent);
    connect("A", kAesFirst, Silent);
    check("the usual ciphers have no end either (the cable): they stay until one has", offeredUsual() &&
          connect("A", kAesFirst) == aes && connect("A", kAesFirst) == chacha && get(kFile).empty());

    connect("A", kAesFirst, how);
    check("no end twice: AES in between", connect("A", kAesFirst) == aes);
    check("... tried once more, no end", connect("A", kAesFirst, how).empty() && offeredAlone());
    for (int i = 0; i < 3; ++i) { check("... AES for good", connect("A", kAesFirst) == aes); restart(); }
    check("... the log says why", said("this phone does not take ChaCha20 alone"));
}
static void twoPhones() {
    fresh();
    check("the first time", connect("A", kAesFirst) == chacha && connect("B", kOld).empty());
    const Untouched file;
    for (int i = 0; i < 4; ++i) check("each its own", connect("A", kAesFirst) == chacha && connect("B", kOld) == aes);
    check("... without a write", file.still());

    fresh();
    connect("A", kAesFirst, Silent);
    check("A had no end, then B comes: ChaCha20 alone for B", connect("B", kAesFirst) == chacha && offeredAlone());
    check("... and the usual ciphers for A", connect("A", kAesFirst) == aes);
    connect("A", kAesFirst, Silent);
    check("A for good, seen as B comes", connect("B", kAesFirst) == chacha && connect("A", kAesFirst) == aes &&
          connect("A", kAesFirst) == aes && connect("B", kAesFirst) == chacha);
}
static void unknownPhone() {
    fresh();
    check("no name: ChaCha20", connect(NULL, kAesFirst) == chacha && !there(kFile));
    check("no name, refused: AES from then on", connect(NULL, kOld).empty() && connect(NULL, kOld) == aes);
    check("... an empty name is the same", connect("", kOld) == aes);
    check("... one with a name is not concerned", connect("A", kAesFirst) == chacha);
}
static void manyPhones() {
    fresh();
    char name[16];
    for (int i = 0; i < 20; ++i) {
        snprintf(name, sizeof(name), "phone%d", i);
        connect(name, kOld);
    }
    check("20 phones: 16 lines", get(kFile).size() == 16 * 19);
    for (int i = 19; i >= 4; --i) {
        snprintf(name, sizeof(name), "phone%d", i);
        connect(name, kAesFirst, Silent);
        check("... the last 16 are known", offeredUsual());
    }
    check("... the oldest are not", connect("phone0", kAesFirst) == chacha && connect("phone3", kAesFirst) == chacha);
}
static void damagedFile() {
    fresh();
    connect("B", kOld);
    const std::string good = get(kFile);
    std::vector<std::string> bad;
    bad.push_back("");
    bad.push_back("\n");
    bad.push_back(good.substr(0, 18));
    bad.push_back(good + "x");
    bad.push_back(good + std::string(19, '\0'));
    bad.push_back(std::string(19, '\0') + good);
    bad.push_back(good.substr(0, 17) + "y\n");
    bad.push_back("G" + good.substr(1));
    bad.push_back(good.substr(0, 16) + "\t" + good.substr(17));
    std::string longer;
    for (int i = 0; i < 17; ++i) longer += good;
    bad.push_back(longer);
    bad.push_back(std::string(3000, 'x'));
    for (size_t i = 0; i < bad.size(); ++i) {
        put(kFile, bad[i]);
        const Untouched file;
        check("damaged: as if empty", connect("B", kAesFirst) == chacha && offeredAlone() && file.still());
        check("... and good again after a refusal", connect("B", kOld).empty() && get(kFile) == good && connect("B", kOld) == aes);
    }
    unlink(kFile);
    mkdir(kFile, 0700);
    check("not even a file", connect("A", kAesFirst) == chacha && connect("B", kOld).empty() && connect("B", kOld) == aes);
    rmdir(kFile);
    for (int i = 0; i < 2; ++i) {
        fresh();
        put(kTry, i ? "0123456789abcdeG" : "");
        check("a damaged mark in RAM is nobody's", connect("A", kAesFirst) == chacha && !there(kFile) && !there(kTry));
    }
}
static void notWritable() {
    fresh();
    chmod(AA_CHACHA_DIR, 0500);
    check("flash not writable: ChaCha20", connect("A", kAesFirst) == chacha && !said("not written"));
    check("... refused", connect("B", kOld).empty() && said("[TLS] aa-chacha20-phones not written: "));
    for (int i = 0; i < 3; ++i) check("... AES until a restart all the same", connect("B", kOld) == aes);
    check("... no end", connect("A", kAesFirst, Silent).empty() && connect("A", kAesFirst) == aes);
    chmod(AA_CHACHA_DIR, 0700);
    check("... nothing was written", !there(kFile) && !there(AA_CHACHA_PHONES ".tmp"));

    fresh();
    std::string ram = kTry;
    ram.erase(ram.rfind('/'));
    chmod(ram.c_str(), 0500);
    check("RAM disk not writable: the usual ciphers", connect("A", kAesFirst) == aes && offeredUsual() && said("not written"));
    chmod(ram.c_str(), 0700);
}
static void offSwitch() {
    fresh();
    connect("B", kOld);
    connect("A", kAesFirst, Silent);
    const std::string file = get(kFile), mark = get(kTry);
    const Untouched before;
    put(kOff, "");
    check("switched off: the phone picks", connect("A", kAesFirst) == aes && offeredUsual());
    std::vector<unsigned> list = offered;
    check("... the log says why", said("[TLS] offering the usual ciphers: aa-chacha20-off\n"));
    check("... for one that refused too", connect("B", kOld) == aes && offered == list);
    connect("A", kAesFirst, Silent);
    connect("C", kAesFirst, Silent);
    check("... nothing remembered", before.still() && get(kFile) == file && get(kTry) == mark);
    unlink(kOff);
    check("... the same list as after a refusal", connect("B", kOld) == aes && offered == list);
    size_t known = 0;
    for (const int* s = mbedtls_ssl_list_ciphersuites(); *s; ++s)
        for (size_t i = 0; i < list.size(); ++i) known += list[i] == static_cast<unsigned>(*s);
    check("... all of it Mbed TLS's own", known == list.size() - 1);   // and the renegotiation mark
}
static void killedProgram() {
    fresh();
    const pid_t child = fork();
    if (!child) {
        nbt::AACryptor unit;
        Bytes out;
        setenv("NBT_AA_PHONE_KEY", "A", 1);
        if (unit.init() && unit.startHandshake(out)) kill(getpid(), SIGKILL);
        _exit(1);
    }
    int status = 0;
    check("our program is killed", waitpid(child, &status, 0) == child && WIFSIGNALED(status));
    check("... the usual ciphers once", there(kTry) && connect("A", kAesFirst) == aes);
    check("... then ChaCha20 alone", connect("A", kAesFirst) == chacha && get(kFile).empty());
}

int main(int argc, char** argv) {
    if (argc < 3) { printf("usage: test certificate key\n"); return 2; }
    certFile = argv[1]; keyFile = argv[2];
    setenv("NBT_AA_TLS_CERT", certFile, 1); setenv("NBT_AA_TLS_KEY", keyFile, 1); setenv("NBT_AA_TLS_CA", certFile, 1);
    setenv("NBT_AA_TLS_PEER", "chain", 1);
    ordinaryPhone();
    refusingPhone(Answers);
    refusingPhone(AlertInPieces);
    noEnd(Silent);
    noEnd(SaysBye);
    noEnd(StopsHalfway);
    noEnd(AlertHalfway);
    twoPhones();
    unknownPhone();
    manyPhones();
    damagedFile();
    notWritable();
    offSwitch();
    killedProgram();

    // the phone's name is in no log and no file
    fresh();
    everLogged.clear();
    const char* name = "Serial-0123.aabbccddeeff";
    connect(name, kOld);
    const std::string file = get(kFile);
    connect(name, kOld);
    connect(name, kAesFirst, Silent);
    check("the name is not in the file", file.size() == 19 && file.find(name) == std::string::npos);
    check("the log has neither the name nor what the file calls it", !everLogged.empty() &&
          everLogged.find(name) == std::string::npos && everLogged.find(file.substr(0, 16)) == std::string::npos);
    fresh();
    printf("%d checks, %d failed\n", checks, failed);
    return failed != 0;
}

# Host test of the session's TLS record check (AASession::checkRxRecord) with the cipher the phone picked.
# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
#
# The function is cut out of the real aa_session.cpp, once as it is and once through scripts/aa_session_overlay.py, and
# compiled with the real AACryptor; a phone made with Mbed TLS (the TLS server, as in Android Auto) makes the records.
# Run on a PC (Linux, Mbed TLS 3.6.7 built with "make lib" in $M, openssl for a certificate, the pinned NBT-AAD checkout):
#   python3 src/android_auto/test_aa_rx_record_host.py $M [local/reference-nbt-aad]
# CXX and CXXFLAGS are taken from the environment (-m32 wants an $M built with it).
import os
import shlex
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.dont_write_bytecode = True
sys.path.insert(0, str(ROOT / "scripts"))
from aa_session_overlay import harden_session  # noqa: E402

HARNESS = r'''
#include "aa_cryptor_mbedtls.cpp"
#include <stdarg.h>
#include <string>

static std::string logged;
static int logLine(const char* format, ...) {
    char line[512];
    va_list args;
    va_start(args, format);
    vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    logged += line;
    return 0;
}

// the members checkRxRecord uses; "before" is the function as upstream has it, "changed" is ours
#define SESSION struct AASession { \
    nbt::AACryptor cryptor_; uint32_t rx_records_; uint64_t rx_seq_next_; bool rx_seq_known_; \
    AASession() : rx_records_(0), rx_seq_next_(0), rx_seq_known_(false) {} \
    void checkRxRecord(uint8_t channel, uint8_t flags, const std::vector<uint8_t>& payload); };
#define printf logLine
namespace before { SESSION
#include "before.inc"
}
namespace changed { SESSION
#include "changed.inc"
}
#undef printf

static int checks, failed;
static void check(const char* what, bool ok) {
    ++checks;
    if (!ok) { ++failed; printf("FAIL %s\n", what); }
}
static int count(const std::string& text, const char* word) {
    int n = 0;
    for (size_t at = text.find(word); at != std::string::npos; at = text.find(word, at + 1)) ++n;
    return n;
}

typedef std::vector<uint8_t> Bytes;

struct Phone {
    mbedtls_ssl_context ssl; mbedtls_ssl_config config; mbedtls_x509_crt cert; mbedtls_pk_context key;
    mbedtls_entropy_context entropy; mbedtls_ctr_drbg_context rng;
    Bytes in, out;
    int suites[2];
    static int send(void* c, const unsigned char* d, size_t n) {
        Phone* p = static_cast<Phone*>(c); p->out.insert(p->out.end(), d, d + n); return static_cast<int>(n);
    }
    static int receive(void* c, unsigned char* d, size_t n) {
        Phone* p = static_cast<Phone*>(c);
        if (p->in.empty()) return MBEDTLS_ERR_SSL_WANT_READ;
        if (n > p->in.size()) n = p->in.size();
        memcpy(d, &p->in[0], n); p->in.erase(p->in.begin(), p->in.begin() + n); return static_cast<int>(n);
    }
    Phone(const char* certFile, const char* keyFile, int suite) {
        suites[0] = suite; suites[1] = 0;
        mbedtls_ssl_init(&ssl); mbedtls_ssl_config_init(&config); mbedtls_x509_crt_init(&cert); mbedtls_pk_init(&key);
        mbedtls_entropy_init(&entropy); mbedtls_ctr_drbg_init(&rng);
        int rc = psa_crypto_init();
        rc |= mbedtls_ctr_drbg_seed(&rng, mbedtls_entropy_func, &entropy, NULL, 0);
        rc |= mbedtls_x509_crt_parse_file(&cert, certFile);
        rc |= mbedtls_pk_parse_keyfile(&key, keyFile, NULL, mbedtls_ctr_drbg_random, &rng);
        rc |= mbedtls_ssl_config_defaults(&config, MBEDTLS_SSL_IS_SERVER, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT);
        mbedtls_ssl_conf_rng(&config, mbedtls_ctr_drbg_random, &rng);
        mbedtls_ssl_conf_ciphersuites(&config, suites);
        rc |= mbedtls_ssl_conf_own_cert(&config, &cert, &key);
        rc |= mbedtls_ssl_setup(&ssl, &config);
        mbedtls_ssl_set_bio(&ssl, this, send, receive, NULL);
        check("the pretend phone is set up", rc == 0);
    }
    ~Phone() {
        mbedtls_ssl_free(&ssl); mbedtls_ssl_config_free(&config); mbedtls_x509_crt_free(&cert); mbedtls_pk_free(&key);
        mbedtls_ctr_drbg_free(&rng); mbedtls_entropy_free(&entropy);
    }
    bool handshake(nbt::AACryptor& unit) {
        Bytes toPhone;
        if (!unit.init() || unit.recordsCarryCounter()) return false;
        if (!unit.startHandshake(toPhone) || unit.recordsCarryCounter()) return false;
        bool done = false;
        for (int i = 0; i < 20 && !(done && unit.isHandshakeComplete()); ++i) {
            in.insert(in.end(), toPhone.begin(), toPhone.end());
            toPhone.clear();
            const int rc = done ? 0 : mbedtls_ssl_handshake(&ssl);
            if (rc == 0) done = true;
            else if (rc != MBEDTLS_ERR_SSL_WANT_READ) return false;
            const Bytes reply = out;
            out.clear();
            if (!reply.empty() && !unit.isHandshakeComplete() &&
                !unit.processHandshakeData(&reply[0], reply.size(), toPhone)) return false;
        }
        return done && unit.isHandshakeComplete();
    }
    Bytes record() {   // one application data record, as a frame from the phone carries it
        unsigned char plain[64] = { 0 };
        out.clear();
        check("the phone's record is made", mbedtls_ssl_write(&ssl, plain, sizeof(plain)) == static_cast<int>(sizeof(plain)));
        const Bytes wire = out;
        out.clear();
        return wire;
    }
};

// the same record to both functions, each one's lines kept apart
struct Both {
    before::AASession old;
    changed::AASession now;
    std::string oldLog, nowLog;
    void feed(const Bytes& record) {
        logged.clear(); old.checkRxRecord(3, 0x0B, record); oldLog += logged;
        logged.clear(); now.checkRxRecord(3, 0x0B, record); nowLog += logged;
    }
};

static void counting(const char* c, const char* k, int suite, const char* name) {
    printf("-- %s\n", name);
    Both both;
    Phone phone(c, k, suite);
    check("handshake", phone.handshake(both.now.cryptor_));
    check("the records carry a counter", both.now.cryptor_.recordsCarryCounter());
    for (int i = 0; i < 2000; ++i) both.feed(phone.record());
    check("in order: the first 32 lines, then silence", count(both.nowLog, "\n") == 32);
    check("in order: no jump", count(both.nowLog, "SEQUENCE JUMP") == 0);
    phone.record();   // lost on the way
    both.feed(phone.record());
    check("a lost record is one more line", count(both.nowLog, "\n") == 33 && count(both.nowLog, "SEQUENCE JUMP") == 1);
    Bytes bad = phone.record();
    bad[0] = 0x16;
    both.feed(bad);
    both.feed(phone.record());
    check("a bad header is logged", count(both.nowLog, "UNEXPECTED HEADER") == 1 && count(both.nowLog, "\n") == 34);
    check("every line is what it was without the change", both.nowLog == both.oldLog);
    both.now.cryptor_.cleanup();
    check("after cleanup: nothing agreed", !both.now.cryptor_.recordsCarryCounter());
}

static void uncounted(const char* c, const char* k, int suite, const char* name) {
    printf("-- %s\n", name);
    Both both;
    Phone phone(c, k, suite);
    check("handshake", phone.handshake(both.now.cryptor_));
    check("the records carry no counter", !both.now.cryptor_.recordsCarryCounter());
    for (int i = 0; i < 5000; ++i) both.feed(phone.record());
    printf("5000 records: %d lines (%d jumps) before the change, %d lines (%d jumps) with it\n", count(both.oldLog, "\n"),
           count(both.oldLog, "SEQUENCE JUMP"), count(both.nowLog, "\n"), count(both.nowLog, "SEQUENCE JUMP"));
    check("the first 32 lines, then silence", count(both.nowLog, "\n") == 32);
    check("no jump", count(both.nowLog, "SEQUENCE JUMP") == 0);
    check("the lines say seq 0", count(both.nowLog, ", seq 0\n") == 32);

    both.nowLog.clear();
    unsigned random = 1;
    for (int i = 0; i < 5000; ++i) {
        Bytes record(5 + 16 + i % 300);
        for (size_t j = 5; j < record.size(); ++j) { random = random * 1103515245u + 12345u; record[j] = random >> 16; }
        const size_t length = record.size() - 5;
        record[0] = 0x17; record[1] = 0x03; record[2] = 0x03; record[3] = length >> 8; record[4] = length & 0xFF;
        both.feed(record);
    }
    check("random bytes: no line at all after the first 32", both.nowLog.empty());

    Bytes bad = phone.record();
    bad[2] = 0x01;
    both.feed(bad);
    check("a bad header is still logged", count(both.nowLog, "UNEXPECTED HEADER") == 1 && count(both.nowLog, "\n") == 1);
    check("... without a jump", count(both.nowLog, "SEQUENCE JUMP") == 0);
    both.nowLog.clear();
    both.feed(Bytes(12, 0x17));
    check("a record too short is still logged", count(both.nowLog, "only 12 bytes") == 1);
}

int main(int argc, char** argv) {
    if (argc < 3) return 2;
    const char *c = argv[1], *k = argv[2];
    setenv("NBT_AA_TLS_CERT", c, 1); setenv("NBT_AA_TLS_KEY", k, 1); setenv("NBT_AA_TLS_CA", c, 1);
    setenv("NBT_AA_TLS_PEER", "chain", 1);
    counting(c, k, MBEDTLS_TLS_ECDHE_RSA_WITH_AES_128_GCM_SHA256, "AES-128-GCM");
    counting(c, k, MBEDTLS_TLS_ECDHE_RSA_WITH_AES_256_GCM_SHA384, "AES-256-GCM");
    counting(c, k, MBEDTLS_TLS_RSA_WITH_AES_128_CCM, "AES-128-CCM");
    counting(c, k, MBEDTLS_TLS_RSA_WITH_AES_128_CCM_8, "AES-128-CCM-8");
    uncounted(c, k, MBEDTLS_TLS_ECDHE_RSA_WITH_CHACHA20_POLY1305_SHA256, "CHACHA20-POLY1305");
    uncounted(c, k, MBEDTLS_TLS_ECDHE_RSA_WITH_AES_128_CBC_SHA256, "AES-128-CBC");   // a random IV in that place
    printf("%d checks, %d failed\n", checks, failed);
    return failed != 0;
}
'''


def function(source):
    start = source.index("void AASession::checkRxRecord(")
    return source[start:source.index("\n}\n", start) + 3]


def main():
    if len(sys.argv) < 2:
        print("usage: test_aa_rx_record_host.py MBEDTLS_DIR [NBT_AAD_CHECKOUT]")
        return 2
    mbedtls = Path(sys.argv[1]).resolve()
    checkout = Path(sys.argv[2]) if len(sys.argv) > 2 else ROOT / "local" / "reference-nbt-aad"
    session = checkout / "milestone-7" / "src" / "aa_session.cpp"
    if not session.is_file():
        print("NBT-AAD reference checkout not found, nothing was tested: " + str(session))
        return 2
    libraries = [mbedtls / "library" / name for name in ("libmbedtls.a", "libmbedx509.a", "libmbedcrypto.a")]
    if not all(path.is_file() for path in libraries):
        print('Mbed TLS not built ("make lib"), nothing was tested: ' + str(mbedtls))
        return 2
    source = session.read_text(encoding="utf-8")
    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp)
        (work / "before.inc").write_text(function(source))
        (work / "changed.inc").write_text(function(harden_session(source)))
        (work / "harness.cpp").write_text(HARNESS)
        subprocess.run(["openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-subj", "/CN=test", "-days", "30",
                        "-keyout", str(work / "key.pem"), "-out", str(work / "cert.pem")], check=True,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        command = [os.environ.get("CXX", "g++"), "-std=gnu++98", "-Wall", "-Wextra"]
        command += shlex.split(os.environ.get("CXXFLAGS", ""))
        command += ["-I" + str(work), "-I" + str(ROOT / "src" / "android_auto"), "-I" + str(mbedtls / "include"),
                    str(work / "harness.cpp")] + [str(path) for path in libraries] + ["-o", str(work / "test")]
        subprocess.run(command, check=True)
        return subprocess.run([str(work / "test"), str(work / "cert.pem"), str(work / "key.pem")]).returncode


if __name__ == "__main__":
    sys.exit(main())

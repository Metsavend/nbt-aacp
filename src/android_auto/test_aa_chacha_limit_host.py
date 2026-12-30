# Host test of the time limit for a phone that is offered ChaCha20 alone (scripts/aa_session_overlay.py): the whole session
# core, as scripts/build_all.py makes it, with a phone at the other end that is silent, only pings, refuses, or takes it.
# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
#
# Run on a PC (Linux, Mbed TLS 3.6.7 built with "make lib" in $M, git, openssl for a certificate, the pinned NBT-AAD checkout);
# it takes 15 s:
#   python3 src/android_auto/test_aa_chacha_limit_host.py $M [local/reference-nbt-aad]
# CXX and CXXFLAGS are taken from the environment (-m32 wants an $M built with it).
import os
import shlex
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.dont_write_bytecode = True
sys.path.insert(0, str(ROOT / "scripts"))
from aa_session_overlay import harden_session  # noqa: E402

HARNESS = r'''
#include "aa_session.hpp"
#include <mbedtls/ssl.h>
#include <mbedtls/entropy.h>
#include <mbedtls/ctr_drbg.h>
#include <psa/crypto.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

typedef std::vector<uint8_t> Bytes;
enum How { Silent, Pings, Refuses, Takes, SilentUsual, Scenarios };
static const char* const kName[] = { "silent", "only pings", "refuses", "takes it", "silent, usual ciphers" };
struct Seen { int over, end, mark, pongs, done; };   // ms from our hello to the session's and to the program's end, ...
static int checks, failed;
static void check(const char* who, const char* what, bool ok) {
    ++checks;
    if (!ok) { ++failed; printf("FAIL %s: %s\n", who, what); }
}
static int ms() {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return static_cast<int>(t.tv_sec % 100000 * 1000 + t.tv_nsec / 1000000);
}
static Bytes in, out;
static int put(void*, const unsigned char* d, size_t n) { out.insert(out.end(), d, d + n); return static_cast<int>(n); }
static int take(void*, unsigned char* d, size_t n) {
    if (in.empty()) return MBEDTLS_ERR_SSL_WANT_READ;
    if (n > in.size()) n = in.size();
    memcpy(d, &in[0], n); in.erase(in.begin(), in.begin() + n); return static_cast<int>(n);
}
static void frame(int fd, unsigned id, const uint8_t* body, size_t n) {   // a plain one on the control channel
    Bytes f;
    const uint8_t head[] = { 0, 3, static_cast<uint8_t>((n + 2) >> 8), static_cast<uint8_t>(n + 2), 0, static_cast<uint8_t>(id) };
    f.insert(f.end(), head, head + 6);
    f.insert(f.end(), body, body + n);
    if (send(fd, &f[0], f.size(), MSG_NOSIGNAL) < 0) {}
}
static bool all(int fd, uint8_t* p, size_t n) { return recv(fd, p, n, MSG_WAITALL) == static_cast<ssize_t>(n); }

static void phone(How how, const char* cert, const char* key, Seen* seen) {
    mbedtls_ssl_context ssl; mbedtls_ssl_config config; mbedtls_x509_crt own; mbedtls_pk_context pk;
    mbedtls_entropy_context entropy; mbedtls_ctr_drbg_context rng;
    mbedtls_ssl_init(&ssl); mbedtls_ssl_config_init(&config); mbedtls_x509_crt_init(&own); mbedtls_pk_init(&pk);
    mbedtls_entropy_init(&entropy); mbedtls_ctr_drbg_init(&rng);
    psa_crypto_init();
    mbedtls_ctr_drbg_seed(&rng, mbedtls_entropy_func, &entropy, NULL, 0);
    mbedtls_x509_crt_parse_file(&own, cert);
    mbedtls_pk_parse_keyfile(&pk, key, NULL, mbedtls_ctr_drbg_random, &rng);
    mbedtls_ssl_config_defaults(&config, MBEDTLS_SSL_IS_SERVER, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT);
    mbedtls_ssl_conf_rng(&config, mbedtls_ctr_drbg_random, &rng);
    mbedtls_ssl_conf_own_cert(&config, &own, &pk);
    if (mbedtls_ssl_setup(&ssl, &config)) _exit(9);
    mbedtls_ssl_set_bio(&ssl, NULL, put, take, NULL);

    int sv[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sv)) _exit(9);
    nbt::AASession session;
    if (!session.start(sv[0])) _exit(9);
    int hello = 0, pinged = 0;
    while (session.isActive() && !(hello && ms() - hello > 14000)) {
        struct pollfd p = { sv[1], POLLIN, 0 };
        const bool ready = poll(&p, 1, 50) > 0;
        if ((how == Pings || how == Takes) && ms() - pinged >= 1000) {
            const uint8_t stamp[] = { 8, 1 };
            pinged = ms();
            frame(sv[1], 11, stamp, 2);
        }
        uint8_t h[4];
        if (!ready || !all(sv[1], h, 4)) continue;
        Bytes b(h[2] << 8 | h[3]);
        if (b.size() < 2 || !all(sv[1], &b[0], b.size()) || h[1] != 3) continue;
        const unsigned id = b[0] << 8 | b[1];
        if (id == 1) {
            const uint8_t version[] = { 0, 1, 0, 7, 0, 0 };
            frame(sv[1], 2, version, 6);
        } else if (id == 12) ++seen->pongs;
        else if (id == 4) seen->done = 1;
        else if (id == 3) {
            if (!hello) hello = ms();
            if (how == Refuses) {
                const uint8_t alert[] = { 21, 3, 3, 0, 2, 2, MBEDTLS_SSL_ALERT_MSG_HANDSHAKE_FAILURE };
                frame(sv[1], 3, alert, 7);
            } else if (how == Takes) {
                in.insert(in.end(), b.begin() + 2, b.end());
                mbedtls_ssl_handshake(&ssl);
                if (!out.empty()) frame(sv[1], 3, &out[0], out.size());
                out.clear();
            }
        }
    }
    seen->over = session.isActive() ? -1 : ms() - hello;
    seen->mark = access("ram-try", F_OK) == 0;
    for (int i = 0; i < 40; ++i) {   // the program's read from the phone goes on
        seen->end = ms() - hello;
        usleep(100000);
    }
    _exit(0);
}

int main(int argc, char** argv) {
    if (argc < 3) return 2;
    setenv("NBT_AA_TLS_CERT", argv[1], 1); setenv("NBT_AA_TLS_KEY", argv[2], 1); setenv("NBT_AA_TLS_CA", argv[1], 1);
    setenv("NBT_AA_TLS_PEER", "chain", 1);
    setenv("NBT_RX_TIMEOUT_S", "12", 1);   // native_service: 15
    Seen* seen = static_cast<Seen*>(mmap(NULL, sizeof(Seen) * Scenarios, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0));
    pid_t pid[Scenarios];
    int status[Scenarios];
    for (int i = 0; i < Scenarios; ++i) {
        pid[i] = fork();
        if (pid[i]) continue;
        char dir[16];
        snprintf(dir, sizeof(dir), "phone%d", i);
        if (mkdir(dir, 0700) || chdir(dir) || !freopen("log.txt", "w", stdout)) _exit(9);
        setvbuf(stdout, NULL, _IOLBF, 0);
        if (i == SilentUsual) fclose(fopen("aa-chacha20-off", "w"));
        phone(static_cast<How>(i), argv[1], argv[2], &seen[i]);
    }
    for (int i = 0; i < Scenarios; ++i) {
        waitpid(pid[i], &status[i], 0);
        printf("%-22s session over after %d ms, program after %d ms, signal %d, pongs %d\n", kName[i], seen[i].over,
               seen[i].end, WIFSIGNALED(status[i]) ? WTERMSIG(status[i]) : 0, seen[i].pongs);
        const bool ours = i != Takes && i != SilentUsual;
        check(kName[i], "the program ends 2 s after a failed try only",
              ours ? WIFSIGNALED(status[i]) && WTERMSIG(status[i]) == SIGALRM && seen[i].end - seen[i].over < 2500
                   : WIFEXITED(status[i]) && WEXITSTATUS(status[i]) == 0);
        check(kName[i], "the mark says how the try went", seen[i].mark == (i == Silent || i == Pings));
    }
    for (int i = Silent; i <= Pings; ++i)
        check(kName[i], "over after 10 s", seen[i].over >= 10000 && seen[i].over < 12000);
    check(kName[Pings], "its pings were answered", seen[Pings].pongs >= 8);
    check(kName[Refuses], "over at once", seen[Refuses].over >= 0 && seen[Refuses].over < 1000);
    check(kName[Takes], "the handshake ends and the session goes on", seen[Takes].done && seen[Takes].over == -1);
    check(kName[SilentUsual], "over after the session's own limit", seen[SilentUsual].over >= 11900 && !seen[SilentUsual].done);
    printf("%d checks, %d failed\n", checks, failed);
    return failed != 0;
}
'''


def main():
    if len(sys.argv) < 2:
        print("usage: test_aa_chacha_limit_host.py MBEDTLS_DIR [NBT_AAD_CHECKOUT]")
        return 2
    mbedtls = Path(sys.argv[1]).resolve()
    core = (Path(sys.argv[2]) if len(sys.argv) > 2 else ROOT / "local" / "reference-nbt-aad") / "milestone-7"
    libraries = [str(mbedtls / "library" / name) for name in ("libmbedtls.a", "libmbedx509.a", "libmbedcrypto.a")]
    if not (core / "src" / "aa_session.cpp").is_file() or not all(map(os.path.isfile, libraries)):
        print('NBT-AAD reference checkout not found or Mbed TLS not built ("make lib"), nothing was tested')
        return 2
    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp)
        for folder in ("src", "include"):
            shutil.copytree(core / folder, work / "milestone-7" / folder)
        src = work / "milestone-7" / "src"
        for path in (work / "milestone-7").rglob("*.[ch]pp"):
            path.write_bytes(path.read_bytes().replace(b"\r\n", b"\n"))
        (src / "aa_session.cpp").write_bytes(harden_session((src / "aa_session.cpp").read_text(encoding="utf-8")).encode())
        shutil.copy(ROOT / "src/android_auto/aa_cryptor_mbedtls.cpp", src / "aa_cryptor.cpp")
        shutil.copy(ROOT / "src/android_auto/aa_cryptor.hpp", src)
        for patch in sorted((ROOT / "patches").glob("nbt-aad-*.patch")):
            subprocess.run(["git", "apply", "--whitespace=nowarn", str(patch)], cwd=tmp, check=True)
        (work / "harness.cpp").write_text(HARNESS)
        subprocess.run(["openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-subj", "/CN=test", "-days", "30",
                        "-keyout", "key.pem", "-out", "cert.pem"], cwd=tmp, check=True, stdout=subprocess.DEVNULL,
                       stderr=subprocess.DEVNULL)
        command = [os.environ.get("CXX", "g++"), "-std=gnu++98"] + shlex.split(os.environ.get("CXXFLAGS", ""))
        # aa_session.cpp has gcc 4.4's idea of narrowing and of what <unistd.h> comes with
        command += ["-w", "-fpermissive", "-include", "unistd.h", '-DAA_CHACHA_DIR="."', '-DAA_CHACHA_TRY="ram-try"',
                    "-I" + str(src), "-I" + str(work / "milestone-7" / "include"), "-I" + str(mbedtls / "include"), "harness.cpp"]
        command += [str(src / name) for name in ("aa_session.cpp", "aa_cryptor.cpp", "audio/audio_acks.cpp", "sdr_builder.cpp",
                                                 "crash_handler.cpp")]
        subprocess.run(command + libraries + ["-lpthread", "-o", "test"], cwd=tmp, check=True)
        result = subprocess.run([str(work / "test"), str(work / "cert.pem"), str(work / "key.pem")], cwd=tmp).returncode
        for log in sorted(work.glob("phone*/log.txt")) if result or "-v" in sys.argv else ():
            print("== %s\n%s" % (log.parent.name, log.read_text(errors="replace")))
        return result


if __name__ == "__main__":
    sys.exit(main())

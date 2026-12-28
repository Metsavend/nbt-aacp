// update.hpp - a new version of NBT Android Auto / CarPlay from the web page, out of the Windows installer itself, installed as
// installer/nbt_aa_installer.py does over SSH.
// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Valentin Radu
//
// The installer (PyInstaller, one file) ends with a list of what is in it; the package's files are in there one by one, each
// packed with zlib, with the manifest that names their targets, modes and SHA-256. The page reads the list and the manifest
// (static/files_*.js) and sends only those: "NBTUPDATE2\n", "version <text>\n", a line "<mode> <size> <SHA-256> <packed size>
// <target>\n" for each file, an empty line, then the packed files one after the other. A target is {slot}/<name> or a path in
// one of our two folders.
//
// Nothing is written before all of it has been unpacked and checked. The version that runs is not touched: the files are
// staged under NbtAndroidAutoUpdate/ with the bootstrap loader/manifest (normal) or guard/srm.cfg (SRM) put in place and
// the request file written last. On the next start of the head unit, the boot service (src/srm/aa_service.h) swaps the
// target slot, leaving the other slot as fallback; a slot that crashes before 2 minutes is not started again.
#ifndef NBT_REMOTE_UPDATE_HPP
#define NBT_REMOTE_UPDATE_HPP

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>
#include <zlib.h>
#include <string>
#include <vector>
#include "sha256.hpp"

namespace update {

typedef std::string Str;
#define NBT_RT "/var/opt/hmi/data/rw/NbtAndroidAutoRT"
#define NBT_PLUGIN "/var/opt/hmi/data/rw/Plugins/NbtAndroidAuto"
#define NBT_SRM "/var/opt/sys"
#define NBT_UPDATE "/var/opt/hmi/data/rw/NbtAndroidAutoUpdate"
enum { kMaxPacked = 48 * 1024 * 1024, kMaxFile = 32 * 1024 * 1024, kMaxFiles = 200, kMaxHead = 64 * 1024, kSpare = 4 * 1024 * 1024 };

struct File { Str target, sum, data; int mode; size_t size; };
struct Package { Str version; std::vector<File> files; };

inline bool goodName(const Str& s) {   // a relative path of plain names
    if (s.empty() || s[0] == '/' || s[s.size() - 1] == '/') return false;
    for (size_t from = 0; from <= s.size();) {
        size_t to = s.find('/', from);
        if (to == Str::npos) to = s.size();
        const Str n = s.substr(from, to - from);
        if (n.empty() || n == "." || n == "..") return false;
        for (size_t i = 0; i < n.size(); ++i) { const char c = n[i]; if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || strchr("._-+", c)) || !c) return false; }
        from = to + 1;
    }
    return true;
}
inline bool goodTarget(const Str& t) {
    if (t.compare(0, 7, "{slot}/") == 0) return t.find('/', 7) == Str::npos && goodName(t.substr(7));
    if (t.compare(0, sizeof(NBT_RT), NBT_RT "/") == 0) return goodName(t.substr(sizeof(NBT_RT))) && t.compare(sizeof(NBT_RT), 5, "slot-") != 0 && t != NBT_RT "/slot";
    if (t.compare(0, sizeof(NBT_PLUGIN), NBT_PLUGIN "/") == 0) return t.find('/', sizeof(NBT_PLUGIN)) == Str::npos && goodName(t.substr(sizeof(NBT_PLUGIN)));
    if (t == NBT_SRM "/libnbt_aa_guard.so" || t == NBT_SRM "/srm.cfg") return true;
    return false;
}
inline bool readAll(const Str& path, Str* out) {
    const int fd = open(path.c_str(), O_RDONLY);
    if (fd < 0) return false;
    struct stat st;
    out->clear();
    bool ok = fstat(fd, &st) == 0 && S_ISREG(st.st_mode);
    if (ok) out->resize((size_t)st.st_size);
    for (size_t at = 0; ok && at < out->size();) { const ssize_t n = read(fd, &(*out)[at], out->size() - at); if (n <= 0) ok = false; else at += (size_t)n; }
    close(fd);
    return ok;
}
// "" or what is wrong with it
inline Str readPackage(const Str& path, Package* p) {
    static const char* const other = "This is not an installer of NBT Android Auto / CarPlay.";
    struct In { FILE* f; ~In() { if (f) fclose(f); } } in = { fopen(path.c_str(), "rb") };
    if (!in.f) return "The file cannot be read.";
    char line[1024];
    if (!fgets(line, sizeof(line), in.f) || strcmp(line, "NBTUPDATE2\n")) return other;
    if (!fgets(line, sizeof(line), in.f) || strncmp(line, "version ", 8)) return other;
    p->version = Str(line + 8);
    p->version.erase(p->version.find_last_not_of("\r\n") + 1);
    if (p->version.empty() || p->version.size() > 80) return other;
    for (size_t i = 0; i < p->version.size(); ++i) if (p->version[i] < ' ' || p->version[i] > '~') return other;
    std::vector<size_t> packed;
    for (;;) {
        if (!fgets(line, sizeof(line), in.f)) return other;
        if (!strcmp(line, "\n")) break;
        char mode[8], sum[65], target[600];
        unsigned long size = 0, small = 0;
        if (sscanf(line, "%7s %lu %64s %lu %599s", mode, &size, sum, &small, target) != 5 || p->files.size() >= kMaxFiles) return other;
        File f;
        f.mode = (int)strtol(mode, 0, 8);
        f.size = size;
        f.sum = sum;
        f.target = target;
        if ((f.mode & ~0755) || !(f.mode & 0400) || size > kMaxFile || small > kMaxFile || f.sum.size() != 64 || !goodTarget(f.target)) return "The installer names a file this program does not install: " + f.target;
        p->files.push_back(f);
        packed.push_back(small);
    }
    bool plugin = false, boot = false;
    Str z;
    for (size_t i = 0; i < p->files.size(); ++i) {
        File& f = p->files[i];
        z.resize(packed[i]);
        if (packed[i] && fread(&z[0], 1, z.size(), in.f) != z.size()) return "The file is not complete.";
        f.data.resize(f.size + 1);        // one more: longer than it says is wrong too
        uLongf n = (uLongf)f.data.size();
        if (uncompress((Bytef*)&f.data[0], &n, (const Bytef*)z.data(), (uLong)z.size()) != Z_OK || n != f.size) return "The file is damaged: " + f.target;
        f.data.resize(f.size);
        if (web::sha256(f.data) != f.sum) return "The file is damaged: " + f.target;
        boot = boot || f.target == "{slot}/boot.sh";
        plugin = plugin || f.target == "{slot}/libNbtAndroidAutoMain.so";
    }
    if (fgetc(in.f) != EOF) return "The file is damaged.";
    return boot && plugin ? "" : other;
}

// whole or not at all: next to it, read back, renamed
inline Str put(const Str& path, const Str& data, int mode) {
    const Str tmp = path + ".tmp";
    const int fd = open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
    bool ok = fd >= 0;
    for (size_t at = 0; ok && at < data.size();) { const ssize_t n = write(fd, data.data() + at, data.size() - at); if (n <= 0) ok = false; else at += (size_t)n; }
    if (fd >= 0) { ok = fsync(fd) == 0 && ok; ok = close(fd) == 0 && ok; }
    Str back;
    ok = ok && readAll(tmp, &back) && back == data && chmod(tmp.c_str(), (mode_t)mode) == 0 && rename(tmp.c_str(), path.c_str()) == 0;
    if (ok) return "";
    const Str why = "Cannot write " + path + ": " + strerror(errno);
    unlink(tmp.c_str());
    return why;
}
inline bool folder(const Str& path) {   // with those above it
    for (size_t at = 1; at != Str::npos;) {
        at = path.find('/', at + 1);
        if (mkdir(path.substr(0, at).c_str(), 0755) != 0 && errno != EEXIST && errno != EROFS && errno != EACCES) return false;
    }
    struct stat st;
    return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}
inline std::vector<Str> names(const Str& path) {
    std::vector<Str> r;
    DIR* const d = opendir(path.c_str());
    for (struct dirent* e; d && (e = readdir(d)) != 0;) if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) r.push_back(e->d_name);
    if (d) closedir(d);
    return r;
}
inline void removeFolder(const Str& path) {   // ours: files only, one level below at the most
    const std::vector<Str> n = names(path);
    for (size_t i = 0; i < n.size(); ++i) if (unlink((path + "/" + n[i]).c_str()) != 0) {
        const std::vector<Str> m = names(path + "/" + n[i]);
        for (size_t k = 0; k < m.size(); ++k) unlink((path + "/" + n[i] + "/" + m[k]).c_str());
        rmdir((path + "/" + n[i]).c_str());
    }
    rmdir(path.c_str());
}

struct Log { virtual ~Log() {} virtual void line(const Str& s) = 0; };
// the slot the loader started at this boot: 'a', 'b' or 0; root: "" (a folder in the tests); info: the loader's file
inline char runningSlot(const Str& info) {
    Str s;
    if (!readAll(info, &s)) return 0;
    const size_t at = s.find("running=");
    return at != Str::npos && (s[at + 8] == 'a' || s[at + 8] == 'b') ? s[at + 8] : (char)0;
}
inline char otherSlot(const Str& root, char running) {   // without a choice: the one that does not run
    Str s;
    if (running) return running == 'a' ? 'b' : 'a';
    return readAll(root + NBT_RT "/slot", &s) && !s.empty() && (s[0] == 'b' || s[0] == 'B') ? 'b' : 'a';
}
inline Str fileLine(const char* what, const Str& path, size_t size) {
    char b[200];
    snprintf(b, sizeof(b), "  %-5s %-34s %9lu bytes", what, path.substr(path.rfind('/') + 1).substr(0, 60).c_str(), (unsigned long)size);
    return b;
}
inline void removeTree(const Str& path) {
    struct stat st;
    if (lstat(path.c_str(), &st) != 0) return;
    if (!S_ISDIR(st.st_mode)) { unlink(path.c_str()); return; }
    const std::vector<Str> n = names(path);
    for (size_t i = 0; i < n.size(); ++i) removeTree(path + "/" + n[i]);
    rmdir(path.c_str());
}

inline bool startsTarget(const Str& target, const char* prefix, size_t prefixLen, Str* rest) {
    if (target.compare(0, prefixLen, prefix) != 0) return false;
    *rest = target.substr(prefixLen);
    return true;
}

// The bootstrap files have to be in place before the next boot can run the boot service (src/srm/aa_service.h).
// Normal mode: swap in the new loader and manifest. SRM mode: write the new guard and srm.cfg directly.
inline Str writeBootstrap(const Package& p, const Str& root, bool srm, Log* log) {
    Str err;
    if (srm) {
        const File* guard = 0;
        const File* cfg = 0;
        if (!folder(root + NBT_SRM)) return "Cannot make the folder " + root + NBT_SRM + ": " + strerror(errno);
        for (size_t i = 0; i < p.files.size(); ++i) {
            if (p.files[i].target == NBT_SRM "/libnbt_aa_guard.so") guard = &p.files[i];
            else if (p.files[i].target == NBT_SRM "/srm.cfg") cfg = &p.files[i];
        }
        if (!guard || !cfg) return "The installer has no SRM guard/srm.cfg.";
        /* Always write the guard before srm.cfg so srm.cfg never points at a missing preload library. */
        if (!(err = put(root + guard->target, guard->data, guard->mode)).empty()) return err;
        if (!(err = put(root + cfg->target, cfg->data, cfg->mode)).empty()) return err;
        unlink((root + NBT_SRM "/libnbt_aa_hook.so").c_str());
        log->line("  SRM guard and srm.cfg written");
        return "";
    }
    const Str rt = root + NBT_RT, plugin = root + NBT_PLUGIN;
    const Str pluginParent = plugin.substr(0, plugin.rfind('/'));
    const Str fresh = rt + "/stage-plugin.new", before = rt + "/stage-plugin.old";
    removeTree(fresh);
    removeTree(before);
    if (!folder(pluginParent)) return "Cannot make the folder " + pluginParent + ": " + strerror(errno);
    if (!folder(fresh)) return "Cannot make the folder " + fresh + ": " + strerror(errno);
    bool any = false;
    for (size_t i = 0; i < p.files.size(); ++i) {
        const File& f = p.files[i];
        Str rest;
        if (!startsTarget(f.target, NBT_PLUGIN "/", sizeof(NBT_PLUGIN), &rest)) continue;
        if (!(err = put(fresh + "/" + rest, f.data, f.mode)).empty()) { removeTree(fresh); return err; }
        any = true;
    }
    if (!any) { removeTree(fresh); return "The installer has no loader/manifest."; }
    removeTree(before);
    if (rename(plugin.c_str(), before.c_str()) == 0) {
        if (rename(fresh.c_str(), plugin.c_str()) != 0) {
            const Str why = strerror(errno);
            rename(before.c_str(), plugin.c_str());
            removeTree(fresh);
            return "Cannot replace " + plugin + ": " + why;
        }
        removeTree(before);
    } else {
        if (rename(fresh.c_str(), plugin.c_str()) != 0) {
            const Str why = strerror(errno);
            removeTree(fresh);
            return "Cannot replace " + plugin + ": " + why;
        }
    }
    log->line("  the loader and the manifest swapped in");
    return "";
}

// Stage the package under NbtAndroidAutoUpdate and write the request last. The boot service (guard or loader)
// applies it on the next start; wanted 0 resolves the inactive slot live from /fs/ram3/nbt-aa-slot-info when running
// (falling back to 'auto' only when no running slot is reported in RAM).
inline Str install(const Package& p, const Str& root, const Str& info, char wanted, bool srm, Log* log, char* slot) {
    const char running = wanted ? (char)0 : runningSlot(info);
    const char target = wanted ? wanted : (running == 'a' ? 'b' : running == 'b' ? 'a' : (char)0);
    *slot = target;
    char b[300];
    snprintf(b, sizeof(b), "Package %s, %lu files", p.version.c_str(), (unsigned long)p.files.size());
    log->line(b);
    if (target) snprintf(b, sizeof(b), "Staging for slot %c", target - 'a' + 'A');
    else snprintf(b, sizeof(b), "Staging for the slot not in use (resolved before install)");
    log->line(b);
    const Str base = root + NBT_UPDATE;
    const Str rwDir = root + "/var/opt/hmi/data/rw";
    size_t need = 0;
    for (size_t i = 0; i < p.files.size(); ++i) {
        const File& f = p.files[i];
        const bool inSrm = f.target.compare(0, sizeof(NBT_SRM), NBT_SRM "/") == 0;
        if (inSrm && !srm) continue;
        need += f.size;
    }
    struct statvfs vfs;
    if ((statvfs(rwDir.c_str(), &vfs) == 0 || statvfs((root + NBT_RT).c_str(), &vfs) == 0) &&
        (double)vfs.f_bavail * vfs.f_frsize < (double)need + kSpare) {
        snprintf(b, sizeof(b), "Not enough space: %lu KB needed, %lu KB free.", (unsigned long)((need + kSpare) >> 10),
                 (unsigned long)((double)vfs.f_bavail * vfs.f_frsize / 1024));
        return b;
    }
    removeTree(base);
    if (!folder(base + "/slot")) return "Cannot make the folder " + base + ": " + strerror(errno);
    Str err;
    size_t staged = 0;
    for (size_t i = 0; i < p.files.size(); ++i) {
        const File& f = p.files[i];
        Str rest, rel;
        const bool inSlot = f.target.compare(0, 7, "{slot}/") == 0;
        const bool inSrm = f.target.compare(0, sizeof(NBT_SRM), NBT_SRM "/") == 0;
        if (inSrm && !srm) continue;
        if (inSlot) rel = "slot/" + f.target.substr(7);
        else if (f.target.compare(0, sizeof(NBT_RT), NBT_RT "/") == 0) rel = "rt/" + f.target.substr(sizeof(NBT_RT));
        else if (f.target.compare(0, sizeof(NBT_PLUGIN), NBT_PLUGIN "/") == 0) rel = "plugin/" + f.target.substr(sizeof(NBT_PLUGIN));
        else if (inSrm) rel = "sys/" + f.target.substr(sizeof(NBT_SRM));
        else return "The installer names a file this program does not install: " + f.target;
        const Str to = base + "/" + rel;
        if (!folder(to.substr(0, to.rfind('/')))) return "Cannot make a folder for " + to;
        log->line(fileLine("stage", to, f.size));
        if (!(err = put(to, f.data, f.mode)).empty()) return err;
        ++staged;
    }
    if (!(err = put(base + "/slot/version", p.version + "\n", 0644)).empty()) return err;
    if (!(err = writeBootstrap(p, root, srm, log)).empty()) return err;
    Str request = "install ";
    request += target ? Str(1, target) : Str("auto");
    request += "\n";
    if (!(err = put(base + "/request", request, 0644)).empty()) return err;
    removeTree(rwDir + "/RHMI-Cache");
    folder(rwDir + "/RHMI-Cache");
    sync();
    snprintf(b, sizeof(b), "Staged %lu files; the boot service installs them on the next start.", (unsigned long)staged);
    log->line(b);
    return "";
}

// Queue an uninstall for the boot service (src/srm/aa_service.h); it removes the plugin, SRM files and this
// request on the next start, before the plugin is loaded.
inline Str queueUninstall(const Str& root) {
    const Str base = root + NBT_UPDATE;
    if (!folder(base)) return "Cannot make the folder " + base + ": " + strerror(errno);
    const Str err = put(base + "/request", "uninstall\n", 0644);
    if (err.empty()) sync();
    return err;
}

}   // namespace update
#endif

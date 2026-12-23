// ssh.hpp - SSH and SFTP on the web interface's port (nbt_remote; docs/REMOTE.md).
// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Valentin Radu
//
// A connection's first bytes tell what it is: an SSH client begins with "SSH-", a browser with a method's letters or a TLS
// record (0x16). One that says nothing for kSilentMs is an SSH client waiting for the server's line first (the protocol
// lets either side begin; a browser always begins). An SSH connection is given to Dropbear, started for it alone
// (dropbear -i: the connection is its stdin and stdout, its log goes where ours goes); nbt_remote keeps nothing of it. So
// no SSH program runs while nobody is connected.
//
// Dropbear's login is the web interface's (src/ssh/nbt_ssh_auth.c): it gets the user and the password in its environment
// and takes them out of it before anything else runs.
#ifndef NBT_REMOTE_SSH_HPP
#define NBT_REMOTE_SSH_HPP

#include <errno.h>
#include <signal.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>
#include <string>
#include <vector>
#ifdef __QNX__
#include <spawn.h>
#endif

extern char** environ;

namespace ssh {

enum What { kNothingYet, kSsh, kOther, kGone };
enum { kSilentMs = 2000 };

// what a new connection's first bytes are; they stay in the socket
inline What look(int fd) {
    char b[4];
    const ssize_t n = recv(fd, b, sizeof(b), MSG_PEEK);
    if (n == 0) return kGone;
    if (n < 0) return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR ? kNothingYet : kGone;
    if (memcmp(b, "SSH-", (size_t)n) != 0) return kOther;
    return n == 4 ? kSsh : kNothingYet;
}

// dropbear, next to this program (exe: its path), for the connection fd; "": started (fd stays the caller's to close)
inline std::string give(int fd, const std::string& exe, const std::string& user, const std::string& password) {
    const size_t slash = exe.rfind('/');
    const std::string program = (slash == std::string::npos ? std::string(".") : exe.substr(0, slash)) + "/dropbear";
    if (access(program.c_str(), X_OK) != 0) return program + ": " + strerror(errno);
    const std::string u = "NBT_SSH_USER=" + user, p = "NBT_SSH_PASSWORD=" + password;
    std::vector<char*> env;
    for (char** e = environ; e && *e; ++e)
        if (strncmp(*e, "NBT_SSH_", 8) != 0 && strncmp(*e, "LD_PRELOAD=", 11) != 0) env.push_back(*e);
    env.push_back((char*)u.c_str());
    env.push_back((char*)p.c_str());
    env.push_back(0);
    // -i: this one connection; -R: the host key is made when there is none yet. Its log goes to stderr (built without syslog)
    char* const argv[] = { (char*)"dropbear", (char*)"-i", (char*)"-R", 0 };
#ifdef __QNX__
    int map[3] = { fd, fd, 2 };   // nothing else of ours is open in it
    struct inheritance inh;
    memset(&inh, 0, sizeof(inh));
    inh.flags = SPAWN_SETSIGDEF | SPAWN_SETSIGMASK | SPAWN_NOZOMBIE;   // nobody waits for it
    sigfillset(&inh.sigdefault);
    sigemptyset(&inh.sigmask);
    return spawn(program.c_str(), 3, map, &inh, argv, &env[0]) < 0 ? program + ": " + strerror(errno) : std::string();
#else
    const pid_t pid = fork();   // the tests' machine: a child that starts it and ends, so nobody has to wait for it
    if (pid < 0) return std::string("fork: ") + strerror(errno);
    if (pid == 0) {
        if (fork() == 0) {
            dup2(fd, 0); dup2(fd, 1);
            for (int i = 3; i < 256; ++i) close(i);
            execve(program.c_str(), argv, &env[0]);
        }
        _exit(0);
    }
    int status = 0;
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
    return std::string();
#endif
}

}   // namespace ssh
#endif

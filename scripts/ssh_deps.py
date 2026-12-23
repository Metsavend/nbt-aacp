"""Dropbear and OpenSSH's sftp-server for "Enable SSH and SFTP on port 8000" (docs/REMOTE.md), taken by build_all.py
into the work folder.

SPDX-License-Identifier: GPL-3.0-only
Copyright (C) 2026 Valentin Radu

  Dropbear 2026.95 (MIT and others, its LICENSE; https://matt.ucc.asn.au/dropbear/dropbear.html, GitHub mkj/dropbear,
  tag DROPBEAR_2026.95), with the libtomcrypt and libtommath it carries: the SSH server, started by nbt_remote for one
  connection (dropbear -i)
  OpenSSH 10.6p2 (BSD, its LICENCE; https://www.openssh.com, GitHub openssh/openssh-portable, tag V_10_6_P2): its
  sftp-server alone, which Dropbear starts for a client's sftp subsystem (sftp, scp, WinSCP)

Each is cloned once into local/ (only the tag, without CR LF conversion) and must be at the expected commit. Neither is
changed and neither is part of this repository: what the head unit needs instead of their configure is ours, in src/ssh
(their config.h for QNX 6.5, Dropbear's options, and the login: nbt_ssh_auth.c). Only the files of the server and of
sftp-server go into the work folder for scripts/build_qnx.py: dropbear/ with sources.txt (what to compile), openssh/
(all of its .c files).
"""
import re
from pathlib import Path

from carplay_deps import checkout

ROOT = Path(__file__).resolve().parents[1]
DROPBEAR = ("dropbear", "DROPBEAR_2026.95", "c83774d6d8271172def0d430af521b4605133e0d",
            "https://github.com/mkj/dropbear.git")
OPENSSH = ("openssh", "V_10_6_P2", "d449e662b6b8b8cb20e852d8084c269af1c5e8f1",
           "https://github.com/openssh/openssh-portable.git")
# sftp-server and what it uses of OpenSSH (its Makefile's SFTPSERVER_OBJS, and of libssh.a what the linker asks for)
SFTP_SERVER = ("sftp-server sftp-common sftp-server-main sftp-realpath xmalloc sshbuf sshbuf-getput-basic sshbuf-misc "
               "log fatal misc ssherr ssherr-nolibcrypto match atomicio addr addrmatch platform-misc platform-pledge "
               "platform-tracing").split()
# headers QNX 6.5 lacks, which OpenSSH includes without asking: empty, as its configure makes them
EMPTY_HEADERS = ("endian.h", "netgroup.h", "util.h")
SHIMS = {"sys/queue.h": '#include "openbsd-compat/sys-queue.h"\n', "sys/tree.h": '#include "openbsd-compat/sys-tree.h"\n',
         "glob.h": '#include "openbsd-compat/glob.h"\n'}


def text(path):
    return path.read_bytes().replace(b"\r\n", b"\n")


def makefile_objects(makefile, names):
    """The .o names of NAME= ... (backslash-continued) in a Makefile.in, for each NAME."""
    found = []
    for name in names:
        match = re.search(r"^%s=((?:.*\\\n)*.*)$" % re.escape(name), makefile, re.M)
        if not match:
            raise SystemExit("Dropbear's Makefile.in: no " + name)
        found += [word for word in match.group(1).replace("\\\n", " ").split() if word.endswith(".o")]
    return found


def guard(options):
    """default_options_guard.h, as Dropbear's ifndef_wrapper.sh makes it: each #define in an #ifndef of its name."""
    return re.sub(r"^( *#define ([^ \n]+) .*)$", r"#ifndef \2\n\1\n#endif", options, flags=re.M)


def add_dropbear(archive):
    path = checkout(*DROPBEAR)
    src = path / "src"
    server = makefile_objects((path / "Makefile.in").read_text(encoding="utf-8"),
                              ("_COMMONOBJS", "_SVROBJS", "_CLISVROBJS"))
    sources = ["src/" + name[:-2] + ".c" for name in server] + ["src/nbt_ssh_auth.c"]
    crypt = path / "libtomcrypt"
    # aes_enc.o is aes.c once more, for encryption alone: not used
    sources += ["libtomcrypt/" + name[:-2] + ".c"
                for name in makefile_objects((crypt / "Makefile.in").read_text(encoding="utf-8"), ("OBJECTS",))
                if name != "src/ciphers/aes/aes_enc.o"]
    sources += ["libtommath/" + item.name for item in sorted((path / "libtommath").glob("*.c"))]
    for folder in ("src", "libtomcrypt/src", "libtommath"):   # the tables some files include are .c too
        for item in sorted((path / folder).rglob("*.[ch]")):
            archive.add("dropbear/" + item.relative_to(path).as_posix(), item.read_bytes())
    archive.add("dropbear/src/default_options_guard.h",
                guard((src / "default_options.h").read_text(encoding="utf-8")).encode())
    ours = ROOT / "src/ssh"
    archive.add("dropbear/src/config.h", text(ours / "dropbear_config.h"))
    archive.add("dropbear/src/localoptions.h", text(ours / "dropbear_localoptions.h"))
    archive.add("dropbear/src/nbt_ssh_auth.c", text(ours / "nbt_ssh_auth.c"))
    archive.add("dropbear/LICENSE", (path / "LICENSE").read_bytes())   # goes with the program (build_qnx.py)
    archive.add("dropbear/sources.txt", ("\n".join(sources) + "\n").encode())   # what build_qnx.py compiles


def add_sftp_server(archive):
    path = checkout(*OPENSSH)
    for name in SFTP_SERVER:
        archive.add("openssh/%s.c" % name, (path / (name + ".c")).read_bytes())
    for header in sorted(path.glob("*.h")):
        archive.add("openssh/" + header.name, header.read_bytes())
    for item in sorted((path / "openbsd-compat").glob("*.[ch]")):
        archive.add("openssh/openbsd-compat/" + item.name, item.read_bytes())
    for name in EMPTY_HEADERS:
        archive.add("openssh/openbsd-compat/include/" + name, b"")
    for name, content in SHIMS.items():
        archive.add("openssh/openbsd-compat/include/" + name, content.encode())
    archive.add("openssh/config.h", text(ROOT / "src/ssh/openssh_config.h"))
    archive.add("openssh/LICENCE", (path / "LICENCE").read_bytes())


def add_ssh_deps(archive):
    add_dropbear(archive)
    add_sftp_server(archive)

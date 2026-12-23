/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu */
/* Dropbear's localoptions.h for the head unit: the server alone, started by nbt_remote for one connection
 * (dropbear -i, docs/REMOTE.md), root's shell for whoever has the web interface's password, files through
 * OpenSSH's sftp-server next to it. */
#ifndef NBT_DROPBEAR_LOCALOPTIONS_H
#define NBT_DROPBEAR_LOCALOPTIONS_H

#define NON_INETD_MODE 0
#define INETD_MODE 1
#define DROPBEAR_REEXEC 0
/* the server is root and so is every session: nothing to switch to after the login */
#define DROPBEAR_SVR_MULTIUSER 1
#define DROPBEAR_SVR_DROP_PRIVS 0

/* one host key, Ed25519, made at the first connection (dropbear -R) and kept in the package's folder */
#define DROPBEAR_RSA 0
#define DROPBEAR_DSS 0
#define DROPBEAR_ECDSA 0
#define DROPBEAR_ED25519 1
#define DROPBEAR_SK_KEYS 0
#define DROPBEAR_DELAY_HOSTKEY 1
#define ED25519_PRIV_FILENAME "/var/opt/hmi/data/rw/NbtAndroidAutoRT/ssh-host-key"

/* the password only (keys: not decided yet) */
#define DROPBEAR_SVR_PASSWORD_AUTH 1
#define DROPBEAR_SVR_PAM_AUTH 0
#define DROPBEAR_SVR_PUBKEY_AUTH 0

#define DROPBEAR_X11FWD 0
#define DROPBEAR_SVR_AGENTFWD 0
#define DROPBEAR_USE_SSH_CONFIG 0
#define DO_MOTD 0

/* where nbt-web-server.sh puts the programs (a copy in RAM, so that an update can replace the slot's) */
#define DROPBEAR_SFTPSERVER 1
#define SFTPSERVER_PATH "/fs/ram3/nbt-web-server/sftp-server"

/* as the web page's terminal (src/remote/term.hpp), then the emulator's folder */
#define DEFAULT_PATH "/proc/boot:/bin:/usr/bin:/sbin:/usr/sbin:/opt/sys/bin:/opt/bin:/opt/mm/bin:/boot/bin"
#define DEFAULT_ROOT_PATH DEFAULT_PATH

#endif

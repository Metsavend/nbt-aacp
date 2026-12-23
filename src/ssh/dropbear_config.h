/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu */
/* Dropbear's config.h for the head unit (QNX 6.5.0, x86, qcc 4.4.2), written by hand in place of its configure:
 * what QNX's headers and libc.so.3 / libsocket.so.3 have (scripts/ssh_deps.py puts it into the work folder as
 * dropbear/src/config.h). No zlib, PAM, syslog or login records: the log goes to stderr, which nbt_remote gives it.
 *
 * The login is the web interface's (docs/REMOTE.md): getpwnam() and crypt() are ours for all of Dropbear
 * (nbt_ssh_auth.c), so no file of Dropbear's is changed. */
#ifndef NBT_DROPBEAR_CONFIG_H
#define NBT_DROPBEAR_CONFIG_H

#define BUNDLED_LIBTOM 1
#define DISABLE_LASTLOG 1
#define DISABLE_PAM 1
#define DISABLE_PUTUTLINE 1
#define DISABLE_PUTUTXLINE 1
#define DISABLE_SYSLOG 1
#define DISABLE_UTMP 1
#define DISABLE_UTMPX 1
#define DISABLE_WTMP 1
#define DISABLE_WTMPX 1
#define DISABLE_ZLIB 1

#define HAVE_BASENAME 1
#define HAVE_CLEARENV 1
#define HAVE_CLOCK_GETTIME 1
#define HAVE_CONST_GAI_STRERROR_PROTO 1
#define HAVE_CRYPT 1
#define HAVE_DAEMON 1
#define HAVE_FORK 1
#define HAVE_FREEADDRINFO 1
#define HAVE_GAI_STRERROR 1
#define HAVE_GETADDRINFO 1
#define HAVE_GETNAMEINFO 1
#define HAVE_HTOLE64 1
#define HAVE_INTTYPES_H 1
#define HAVE_LIBGEN_H 1
#define HAVE_NETDB_H 1
#define HAVE_NETINET_IN_H 1
#define HAVE_NETINET_IN_SYSTM_H 1
#define HAVE_NETINET_TCP_H 1
#define HAVE_PATHS_H 1
#define HAVE_PUTENV 1
#define HAVE_STDINT_H 1
#define HAVE_STDIO_H 1
#define HAVE_STDLIB_H 1
#define HAVE_STRINGS_H 1
#define HAVE_STRING_H 1
#define HAVE_STRLCAT 1
#define HAVE_STRLCPY 1
#define HAVE_STRUCT_ADDRINFO 1
#define HAVE_STRUCT_IN6_ADDR 1
#define HAVE_STRUCT_SOCKADDR_IN6 1
#define HAVE_STRUCT_SOCKADDR_STORAGE 1
#define HAVE_STRUCT_SOCKADDR_STORAGE_SS_FAMILY 1
#define HAVE_SYS_STAT_H 1
#define HAVE_SYS_TYPES_H 1
#define HAVE_SYS_UIO_H 1
#define HAVE_SYS_WAIT_H 1
#define HAVE_UINT16_T 1
#define HAVE_UINT32_T 1
#define HAVE_UINT8_T 1
#define HAVE_UNISTD_H 1
#define HAVE_WRITEV 1
#define STDC_HEADERS 1

#define PACKAGE_NAME ""
#define PACKAGE_STRING ""
#define PACKAGE_VERSION ""

/* htole64() and its like are macros of QNX's network headers */
#include <sys/types.h>
#include <net/netbyte.h>

/* QNX 6.5 has no O_NOFOLLOW (Dropbear opens a file it is to write with it) */
#define O_NOFOLLOW 0

/* the web interface's user and password instead of /etc/passwd's (nbt_ssh_auth.c) */
#include <pwd.h>
struct passwd* nbt_ssh_getpwnam(const char* name);
char* nbt_ssh_crypt(const char* password, const char* salt);
#define getpwnam nbt_ssh_getpwnam
#define crypt nbt_ssh_crypt

/* a session's environment: Dropbear's own variables, and the libraries' folders the car's programs need */
#include <stdlib.h>
int nbt_ssh_clearenv(void);
#define clearenv nbt_ssh_clearenv

/* root's groups are not looked up (the session is root with group 0; /etc/group may not be there) */
#include <grp.h>
#include <unistd.h>
#define initgroups(name, group) 0

/* QNX 6.5's libc has no strnlen() */
#include <stddef.h>
size_t nbt_ssh_strnlen(const char* s, size_t max);
#define strnlen nbt_ssh_strnlen

#endif

"""Checked transformations of the pinned upstream session; never edit its checkout.

These changes are for our Mbed TLS port. Fail closed if upstream text changes.
Derived from NBT-AAD, Copyright (c) 2026 nanaisu.
SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
"""


def harden_session(source):
    def replace(old, new):
        nonlocal source
        if source.count(old) != 1:
            raise ValueError("Session overlay anchor changed: " + old[:90])
        source = source.replace(old, new)

    replace('void AASession::sessionLoop() {', '''void AASession::sessionLoop() {
    // The session thread owns TLS. A reconnect must not inherit old keys/state.
    cryptor_.cleanup();
    enum Phase { AwaitVersion, Handshaking, Ready };
    Phase phase = AwaitVersion;''')
    replace('''            if (!verbose && (channel == 6 || channel == 9 || channel == 12 || channel == 14 ||
                             channel == AA_CH_SYSTEM_AUDIO)) {''', '''            if (!verbose && (channel == 0 || channel == 6 || channel == 8 || channel == 9 || channel == 10 ||
                             channel == 12 || channel == 14 || channel == AA_CH_SYSTEM_AUDIO)) {''')
    replace('        noteRx(channel, flags, length);', '''        if (channel >= 32 || length == 0 || ((flags & 0x08) && phase != Ready)) {
            printf("[AASession] Invalid channel, empty frame or premature encryption.\\n");
            break;
        }
        noteRx(channel, flags, length);''')
    start = source.index('                    printf("[AASession] Failed to decrypt encrypted frame')
    end = source.index('\n                }', start)
    replace(source[start:end], '''                    // WANT_READ is not a TLS failure. Preserve any AA fragments.
                    if (cryptor_.isHandshakeComplete()) continue;
                    printf("[AASession] Terminal TLS read error: %s\\n", cryptor_.lastError());
                    break;''')
    # ChaCha20-Poly1305 records have no explicit nonce: bytes 5..12 are ciphertext there, so counting them logged a
    # "SEQUENCE JUMP" for every record. No counter, no jump; the other record lines stay and say "seq 0".
    replace('    for (int i = 5; i < 13; ++i) seq = (seq << 8) | p[i];', '''    const bool counted = cryptor_.recordsCarryCounter();
    for (int i = 5; counted && i < 13; ++i) seq = (seq << 8) | p[i];''')
    replace('    rx_seq_known_ = true;', '    rx_seq_known_ = counted;')
    replace('            noteRxMsg(msg_id);', '''            const bool version = channel == 0 && msg_id == 2;
            const bool tls = channel == 0 && msg_id == 3;
            const bool ping = channel == 0 && msg_id == 11;
            if (frame_data.size() < 2 ||
                (version && (phase != AwaitVersion || (flags & 0x08))) ||
                (tls && (phase != Handshaking || (flags & 0x08))) ||
                (!version && !tls && !ping && (phase != Ready || !(flags & 0x08)))) {
                printf("[AASession] Message rejected in current authentication phase.\\n");
                break;
            }
            noteRxMsg(msg_id);''')
    replace('                if (msg_id == 2) { // VersionResponse', '''                if (msg_id == 2) { // VersionResponse
                    if (frame_data.size() < 8) break;''')
    start = source.index('                        // Status 0 =')
    end = source.index('                        printf("[Feature] aa_version:', start)
    replace(source[start:end], '''                        if (status != 0 || major != 1) {
                            printf("[AASession] Protocol refused: %u.%u status=%u\\n", major, minor, status);
                            break;
                        }
''')
    start = source.index('                        // Step 2: Initialize Cryptor')
    end = source.index('\n                    }\n                } else if (msg_id == 3)', start)
    replace(source[start:end], '''                        std::vector<uint8_t> tls_client_hello;
                        if (!cryptor_.init() || !cryptor_.startHandshake(tls_client_hello) ||
                            !sendSslHandshake(tls_client_hello)) {
                            printf("[AASession] TLS initialization failed: %s\\n", cryptor_.lastError());
                            break;
                        }
                        phase = Handshaking;''')
    replace('''                        printf("[AASession] Ignoring empty SSL handshake message.\\n");
                        continue;''', '''                        printf("[AASession] Empty SSL handshake message.\\n");
                        break;''')
    replace('                    cryptor_.processHandshakeData(&frame_data[2], frame_data.size() - 2, tls_out);', '''                    if (!cryptor_.processHandshakeData(&frame_data[2], frame_data.size() - 2, tls_out)) {
                        printf("[AASession] TLS handshake failed: %s\\n", cryptor_.lastError());
                        break;
                    }''')
    replace('                        sendSslHandshake(tls_out);', '                        if (!sendSslHandshake(tls_out)) break;')
    replace('                        sendAuthComplete();', '''                        if (!sendAuthComplete()) break;
                        phase = Ready;''')
    replace('                    sendServiceDiscoveryResponse();', '                    if (!sendServiceDiscoveryResponse()) break;')
    # ChaCha20 alone (aa_cryptor_mbedtls.cpp) and a phone that neither answers nor hangs up: 10 s, also when it still pings, not
    # the 15 s of silence a session may have. The program itself ends only when its read from the phone gives up, up to 20 s
    # after the phone's last byte, and native_service's next try, with the usual ciphers, waits for that: 2 s then, so after
    # a refusal too.
    replace('''    const bool need_select = (limit_ms != 0) || have_wake;
    while (total < length && isRunning()) {''', '''    const bool need_select = (limit_ms != 0) || have_wake;
    while (total < length && isRunning()) {
        if (cryptor_.chachaTryMs() > 10000) {
            printf("[TLS] ChaCha20 alone: no end of the handshake within 10 s, giving up\\n");
            return false;
        }''')
    replace('    printf("[AASession] Session loop terminated.\\n");', '''    if (cryptor_.chachaTryMs() >= 0) alarm(2);
    cryptor_.cleanup();
    printf("[AASession] Session loop terminated.\\n");''')
    return source

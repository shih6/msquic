/*++

    Copyright (c) Microsoft Corporation.
    Licensed under the MIT License.

Abstract:

    TLS Stub Implementation for QUIC - No real TLS, uses hardcoded keys.
    Allows msquic to work on Windows 10 kernel mode where Schannel
    does not support TLS 1.3. Both endpoints must use this stub.

    Use with QUIC_PARAM_CONN_DISABLE_1RTT_ENCRYPTION to disable
    1-RTT payload encryption (requires QUIC_API_ENABLE_INSECURE_FEATURES).

    The stub generates real TLS-framed ClientHello/ServerHello messages
    (with ALPN and QUIC transport parameter extensions) because the QUIC
    core parses them BEFORE handing data to the TLS layer.

    Handshake protocol (3-step, matching QUIC key progression):

      Client                              Server
        |--- ClientHello (Initial) ------->|
        |<-- ServerHello  (Initial) -------|
        |<-- Finished     (Handshake) -----|
        |--- Finished     (Handshake) ---->|
        [Connected]                        [Connected]

Environment:

    Windows user mode or kernel mode

--*/

#include "platform_internal.h"

#ifdef QUIC_CLOG
#include "tls_stub.c.clog.h"
#endif

//
// Debug logging for stub handshake tracing.
// Uses DbgPrint in kernel mode, printf in user mode.
//
#define STUB_LOG_VERBOSE 0   // Set to 1 to enable handshake tracing
#if STUB_LOG_VERBOSE
#ifdef _KERNEL_MODE
#define STUB_LOG(fmt, ...) DbgPrintEx(DPFLTR_IHVNETWORK_ID, DPFLTR_INFO_LEVEL, "[tls_stub] " fmt "\n", ##__VA_ARGS__)
#else
#include <stdio.h>
#define STUB_LOG(fmt, ...) printf("[tls_stub] " fmt "\n", ##__VA_ARGS__)
#endif
#else
#define STUB_LOG(fmt, ...) ((void)0)
#ifndef _KERNEL_MODE
#include <stdio.h>
#endif
#endif

//
// The stub prepends a TLS extension header for transport parameters.
// The header is: [2B ExtType][2B ExtLen] = 4 bytes, PLUS a 2-byte
// length prefix for the ALPN-style wrapping that Schannel uses.
//
// Actually, for the stub, CxPlatTlsTPHeaderSize = 0 means the core
// passes raw encoded TP to us without any header. We embed it ourselves
// into TLS extension format.
//
uint16_t CxPlatTlsTPHeaderSize = 0;

// ============================================================================
// TLS handshake message type codes
// ============================================================================
#define TLS_HS_CLIENT_HELLO     1
#define TLS_HS_SERVER_HELLO     2
#define TLS_HS_FINISHED        20

// TLS extension type for QUIC transport parameters (RFC 9001)
#define TLS_EXT_QUIC_TP        0x0039
// TLS extension type for ALPN (RFC 7301)
#define TLS_EXT_ALPN           0x0010

// TLS constants
#define TLS_VERSION_12         0x0303
#define TLS_RANDOM_LEN         32
#define TLS_HS_HEADER_LEN      4

//
// Hardcoded secrets for key derivation. Both endpoints use the same values
// so they derive identical keys.
//
static const CXPLAT_SECRET StubClientSecret = {
    CXPLAT_HASH_SHA256,
    CXPLAT_AEAD_AES_128_GCM,
    {
        0x7a, 0x8b, 0x3c, 0x4d, 0x5e, 0x6f, 0x70, 0x81,
        0x92, 0xa3, 0xb4, 0xc5, 0xd6, 0xe7, 0xf8, 0x09,
        0x1a, 0x2b, 0x3c, 0x4d, 0x5e, 0x6f, 0x70, 0x81,
        0x92, 0xa3, 0xb4, 0xc5, 0xd6, 0xe7, 0xf8, 0x09
    }
};

static const CXPLAT_SECRET StubServerSecret = {
    CXPLAT_HASH_SHA256,
    CXPLAT_AEAD_AES_128_GCM,
    {
        0xf8, 0xe7, 0xd6, 0xc5, 0xb4, 0xa3, 0x92, 0x81,
        0x70, 0x6f, 0x5e, 0x4d, 0x3c, 0x2b, 0x1a, 0x09,
        0xf8, 0xe7, 0xd6, 0xc5, 0xb4, 0xa3, 0x92, 0x81,
        0x70, 0x6f, 0x5e, 0x4d, 0x3c, 0x2b, 0x1a, 0x09
    }
};

//
// Simplified security config - no Schannel handles.
//
typedef struct CXPLAT_SEC_CONFIG {
    QUIC_CREDENTIAL_FLAGS Flags;
    CXPLAT_TLS_CALLBACKS Callbacks;
} CXPLAT_SEC_CONFIG;

//
// Simplified TLS context.
//
typedef struct CXPLAT_TLS {
    BOOLEAN IsServer;
    BOOLEAN GeneratedFirstPayload;
    BOOLEAN KeysDerived;
    BOOLEAN PeerTransportParamsReceived;
    BOOLEAN HandshakeComplete;

    CXPLAT_SEC_CONFIG* SecConfig;
    QUIC_CONNECTION* Connection;
    const QUIC_HKDF_LABELS* HkdfLabels;

    const uint8_t* AlpnBuffer;
    uint16_t AlpnBufferLength;

    const uint8_t* LocalTPBuffer;
    uint32_t LocalTPLength;

    QUIC_TLS_SECRETS* TlsSecrets;
} CXPLAT_TLS;

// ============================================================================
// Helpers: Big-endian writers
// ============================================================================

static
void
StubWriteUint16Be(
    _Out_writes_(2) uint8_t* Dest,
    _In_ uint16_t Value
    )
{
    Dest[0] = (uint8_t)(Value >> 8);
    Dest[1] = (uint8_t)(Value);
}

static
void
StubWriteUint24Be(
    _Out_writes_(3) uint8_t* Dest,
    _In_ uint32_t Value
    )
{
    Dest[0] = (uint8_t)(Value >> 16);
    Dest[1] = (uint8_t)(Value >> 8);
    Dest[2] = (uint8_t)(Value);
}

// ============================================================================
// Helper: Derive all handshake and 1-RTT keys from stub secrets.
// ============================================================================
static
QUIC_STATUS
StubDeriveKeys(
    _In_ BOOLEAN IsServer,
    _In_ const QUIC_HKDF_LABELS* HkdfLabels,
    _Inout_ CXPLAT_TLS_PROCESS_STATE* State
    )
{
    QUIC_STATUS Status;

    const CXPLAT_SECRET* ReadSecret =
        IsServer ? &StubClientSecret : &StubServerSecret;
    const CXPLAT_SECRET* WriteSecret =
        IsServer ? &StubServerSecret : &StubClientSecret;

    STUB_LOG("  DeriveKeys: IsServer=%d", (int)IsServer);

    Status = QuicPacketKeyDerive(
        QUIC_PACKET_KEY_HANDSHAKE, HkdfLabels, ReadSecret,
        "stub hs read", TRUE,
        &State->ReadKeys[QUIC_PACKET_KEY_HANDSHAKE]);
    if (QUIC_FAILED(Status)) {
        STUB_LOG("  DeriveKeys: HS ReadKey FAILED 0x%x", (unsigned)Status);
        return Status;
    }
    STUB_LOG("  DeriveKeys: HS ReadKey OK");

    Status = QuicPacketKeyDerive(
        QUIC_PACKET_KEY_HANDSHAKE, HkdfLabels, WriteSecret,
        "stub hs write", TRUE,
        &State->WriteKeys[QUIC_PACKET_KEY_HANDSHAKE]);
    if (QUIC_FAILED(Status)) {
        STUB_LOG("  DeriveKeys: HS WriteKey FAILED 0x%x", (unsigned)Status);
        return Status;
    }
    STUB_LOG("  DeriveKeys: HS WriteKey OK");

    Status = QuicPacketKeyDerive(
        QUIC_PACKET_KEY_1_RTT, HkdfLabels, ReadSecret,
        "stub 1rtt read", TRUE,
        &State->ReadKeys[QUIC_PACKET_KEY_1_RTT]);
    if (QUIC_FAILED(Status)) {
        STUB_LOG("  DeriveKeys: 1RTT ReadKey FAILED 0x%x", (unsigned)Status);
        return Status;
    }
    STUB_LOG("  DeriveKeys: 1RTT ReadKey OK");

    Status = QuicPacketKeyDerive(
        QUIC_PACKET_KEY_1_RTT, HkdfLabels, WriteSecret,
        "stub 1rtt write", TRUE,
        &State->WriteKeys[QUIC_PACKET_KEY_1_RTT]);
    if (QUIC_FAILED(Status)) {
        STUB_LOG("  DeriveKeys: 1RTT WriteKey FAILED 0x%x", (unsigned)Status);
        return Status;
    }
    STUB_LOG("  DeriveKeys: 1RTT WriteKey OK - all keys derived");

    return QUIC_STATUS_SUCCESS;
}

// ============================================================================
// Helper: Ensure the output buffer has room for 'Need' more bytes.
// Returns pointer to the write position, or NULL on failure.
// ============================================================================
static
uint8_t*
StubEnsureBuffer(
    _Inout_ CXPLAT_TLS_PROCESS_STATE* State,
    _In_ uint32_t Need
    )
{
    uint32_t Required = (uint32_t)State->BufferLength + Need;
    if (Required > UINT16_MAX) {
        return NULL;
    }
    if (State->BufferAllocLength < (uint16_t)Required) {
        uint16_t NewLen = (uint16_t)Required;
        uint8_t* NewBuf = CXPLAT_ALLOC_NONPAGED(NewLen, QUIC_POOL_TLS_BUFFER);
        if (NewBuf == NULL) {
            return NULL;
        }
        CxPlatZeroMemory(NewBuf, NewLen);
        if (State->BufferLength > 0 && State->Buffer != NULL) {
            _Analysis_assume_(NewLen >= State->BufferLength);
            CxPlatCopyMemory(NewBuf, State->Buffer, State->BufferLength);
        }
        if (State->Buffer != NULL) {
            CXPLAT_FREE(State->Buffer, QUIC_POOL_TLS_BUFFER);
        }
        State->Buffer = NewBuf;
        State->BufferAllocLength = NewLen;
    }
    return State->Buffer + State->BufferLength;
}

static
void
StubAdvanceBuffer(
    _Inout_ CXPLAT_TLS_PROCESS_STATE* State,
    _In_ uint32_t Written
    )
{
    State->BufferLength += (uint16_t)Written;
    State->BufferTotalLength += Written;
}

// ============================================================================
// Build a TLS ClientHello message with ALPN and QUIC TP extensions.
//
// Format (TLS 1.3 ClientHello):
//   [1B type=0x01][3B body_len]
//   [2B version=0x0303][32B random][1B session_id_len=0]
//   [2B cipher_suites_len=2][2B TLS_AES_128_GCM_SHA256=0x1301]
//   [1B compression_len=1][1B null_compression=0]
//   [2B extensions_total_len]
//     [2B ALPN_ext_type=0x0010][2B ALPN_ext_len]
//       [2B ALPN_list_len][...ALPN entries...]
//     [2B QUIC_TP_ext_type=0x0039][2B QUIC_TP_ext_len]
//       [...raw TP data...]
// ============================================================================
static
QUIC_STATUS
StubWriteTlsClientHello(
    _In_reads_(AlpnLen) const uint8_t* Alpn,
    _In_ uint16_t AlpnLen,
    _In_reads_(TpLen) const uint8_t* Tp,
    _In_ uint32_t TpLen,
    _Inout_ CXPLAT_TLS_PROCESS_STATE* State
    )
{
    //
    // Calculate sizes.
    //
    uint16_t AlpnExtPayload = 2 + AlpnLen;         // [2B list_len][ALPN entries]
    uint16_t AlpnExtLen = 4 + AlpnExtPayload;      // [2B type][2B len][payload]
    uint16_t TpExtLen = 4 + (uint16_t)TpLen;        // [2B type][2B len][TP data]
    uint16_t ExtensionsLen = AlpnExtLen + TpExtLen;

    uint32_t BodyLen =
        2 +                     // Version
        TLS_RANDOM_LEN +        // Random
        1 +                     // Session ID length (0)
        2 + 2 +                 // CipherSuites (len=2, one suite)
        1 + 1 +                 // Compression (len=1, null)
        2 + ExtensionsLen;      // Extensions

    uint32_t TotalLen = TLS_HS_HEADER_LEN + BodyLen;

    uint8_t* Dest = StubEnsureBuffer(State, TotalLen);
    if (Dest == NULL) {
        return QUIC_STATUS_OUT_OF_MEMORY;
    }
    UNREFERENCED_PARAMETER(TotalLen); // Used only in DBG_ASSERT

    //
    // TLS handshake header.
    //
    *Dest++ = TLS_HS_CLIENT_HELLO;
    StubWriteUint24Be(Dest, BodyLen); Dest += 3;

    //
    // ClientHello body.
    //
    StubWriteUint16Be(Dest, TLS_VERSION_12); Dest += 2;    // Version

    CxPlatZeroMemory(Dest, TLS_RANDOM_LEN);                // Random (zeros)
    Dest[0] = 0xDE; Dest[1] = 0xAD;                        // marker
    Dest += TLS_RANDOM_LEN;

    *Dest++ = 0;                                            // Session ID len = 0

    StubWriteUint16Be(Dest, 2); Dest += 2;                 // CipherSuites len = 2
    StubWriteUint16Be(Dest, 0x1301); Dest += 2;            // TLS_AES_128_GCM_SHA256

    *Dest++ = 1;                                            // Compression len = 1
    *Dest++ = 0;                                            // null compression

    //
    // Extensions.
    //
    StubWriteUint16Be(Dest, ExtensionsLen); Dest += 2;

    // ALPN extension
    StubWriteUint16Be(Dest, TLS_EXT_ALPN); Dest += 2;
    StubWriteUint16Be(Dest, AlpnExtPayload); Dest += 2;
    StubWriteUint16Be(Dest, AlpnLen); Dest += 2;
    if (AlpnLen > 0) {
        CxPlatCopyMemory(Dest, Alpn, AlpnLen); Dest += AlpnLen;
    }

    // QUIC TP extension
    StubWriteUint16Be(Dest, TLS_EXT_QUIC_TP); Dest += 2;
    StubWriteUint16Be(Dest, (uint16_t)TpLen); Dest += 2;
    if (TpLen > 0) {
        CxPlatCopyMemory(Dest, Tp, TpLen); Dest += TpLen;
    }

    StubAdvanceBuffer(State, TLS_HS_HEADER_LEN + BodyLen);
    return QUIC_STATUS_SUCCESS;
}

// ============================================================================
// Build a TLS ServerHello message (minimal, just needs valid TLS framing).
// The core does NOT parse ServerHello deeply, it just checks framing.
// ============================================================================
static
QUIC_STATUS
StubWriteTlsServerHello(
    _Inout_ CXPLAT_TLS_PROCESS_STATE* State
    )
{
    //
    // Minimal ServerHello: version + random + session_id(0) + cipher + compression
    //
    uint32_t BodyLen =
        2 +                     // Version
        TLS_RANDOM_LEN +        // Random
        1 +                     // Session ID length (0)
        2 +                     // CipherSuite
        1;                      // Compression

    uint32_t TotalLen = TLS_HS_HEADER_LEN + BodyLen;

    uint8_t* Dest = StubEnsureBuffer(State, TotalLen);
    if (Dest == NULL) {
        return QUIC_STATUS_OUT_OF_MEMORY;
    }
    UNREFERENCED_PARAMETER(TotalLen);

    *Dest++ = TLS_HS_SERVER_HELLO;
    StubWriteUint24Be(Dest, BodyLen); Dest += 3;

    StubWriteUint16Be(Dest, TLS_VERSION_12); Dest += 2;

    CxPlatZeroMemory(Dest, TLS_RANDOM_LEN);
    Dest[0] = 0xBE; Dest[1] = 0xEF;
    Dest += TLS_RANDOM_LEN;

    *Dest++ = 0;                        // Session ID len = 0
    StubWriteUint16Be(Dest, 0x1301); Dest += 2;   // CipherSuite
    *Dest++ = 0;                        // Compression

    StubAdvanceBuffer(State, TLS_HS_HEADER_LEN + BodyLen);
    return QUIC_STATUS_SUCCESS;
}

// ============================================================================
// Build a TLS Finished message (minimal, carries our ALPN + TP as payload).
// Used at Handshake level to carry transport parameters.
// ============================================================================
static
QUIC_STATUS
StubWriteTlsFinished(
    _In_reads_(AlpnLen) const uint8_t* Alpn,
    _In_ uint16_t AlpnLen,
    _In_reads_(TpLen) const uint8_t* Tp,
    _In_ uint32_t TpLen,
    _Inout_ CXPLAT_TLS_PROCESS_STATE* State
    )
{
    //
    // We pack our stub data (ALPN + TP) inside a TLS Finished message body.
    // The QUIC core doesn't parse Finished content, it just checks the
    // TLS handshake framing header [1B type][3B length].
    //
    // Body: [2B AlpnLen][Alpn][2B TpLen][Tp]
    //
    uint32_t BodyLen = 2 + AlpnLen + 2 + TpLen;
    uint32_t TotalLen = TLS_HS_HEADER_LEN + BodyLen;

    uint8_t* Dest = StubEnsureBuffer(State, TotalLen);
    if (Dest == NULL) {
        return QUIC_STATUS_OUT_OF_MEMORY;
    }
    UNREFERENCED_PARAMETER(TotalLen);

    *Dest++ = TLS_HS_FINISHED;
    StubWriteUint24Be(Dest, BodyLen); Dest += 3;

    StubWriteUint16Be(Dest, AlpnLen); Dest += 2;
    if (AlpnLen > 0) {
        CxPlatCopyMemory(Dest, Alpn, AlpnLen); Dest += AlpnLen;
    }

    StubWriteUint16Be(Dest, (uint16_t)TpLen); Dest += 2;
    if (TpLen > 0) {
        CxPlatCopyMemory(Dest, Tp, TpLen); Dest += TpLen;
    }

    StubAdvanceBuffer(State, TLS_HS_HEADER_LEN + BodyLen);
    return QUIC_STATUS_SUCCESS;
}

// ============================================================================
// Build a minimal TLS Finished message (no payload, just header).
// ============================================================================
static
QUIC_STATUS
StubWriteTlsFinishedEmpty(
    _Inout_ CXPLAT_TLS_PROCESS_STATE* State
    )
{
    return StubWriteTlsFinished(NULL, 0, NULL, 0, State);
}

// ============================================================================
// Parse a TLS handshake message header and return body pointer/length.
// ============================================================================
static
QUIC_STATUS
StubParseTlsMessage(
    _In_reads_(BufferLength) const uint8_t* Buffer,
    _In_ uint32_t BufferLength,
    _Out_ uint8_t* Type,
    _Out_ const uint8_t** Body,
    _Out_ uint32_t* BodyLen,
    _Out_ uint32_t* Consumed
    )
{
    if (BufferLength < TLS_HS_HEADER_LEN) {
        return QUIC_STATUS_INVALID_PARAMETER;
    }

    *Type = Buffer[0];
    *BodyLen =
        ((uint32_t)Buffer[1] << 16) |
        ((uint32_t)Buffer[2] << 8) |
        ((uint32_t)Buffer[3]);

    uint32_t Total = TLS_HS_HEADER_LEN + *BodyLen;
    if (BufferLength < Total) {
        return QUIC_STATUS_INVALID_PARAMETER;
    }

    *Body = Buffer + TLS_HS_HEADER_LEN;
    *Consumed = Total;
    return QUIC_STATUS_SUCCESS;
}

// ============================================================================
// Parse stub data from a TLS Finished body: [2B AlpnLen][Alpn][2B TpLen][Tp]
// ============================================================================
static
QUIC_STATUS
StubParseFinishedBody(
    _In_reads_(BodyLen) const uint8_t* Body,
    _In_ uint32_t BodyLen,
    _Out_ const uint8_t** Alpn,
    _Out_ uint16_t* AlpnLen,
    _Out_ const uint8_t** Tp,
    _Out_ uint16_t* TpLen
    )
{
    if (BodyLen < 4) {
        return QUIC_STATUS_INVALID_PARAMETER;
    }

    *AlpnLen = (uint16_t)((Body[0] << 8) | Body[1]);
    Body += 2; BodyLen -= 2;

    if (BodyLen < *AlpnLen + 2u) {
        return QUIC_STATUS_INVALID_PARAMETER;
    }

    *Alpn = Body;
    Body += *AlpnLen; BodyLen -= *AlpnLen;

    *TpLen = (uint16_t)((Body[0] << 8) | Body[1]);
    Body += 2; BodyLen -= 2;

    if (BodyLen < *TpLen) {
        return QUIC_STATUS_INVALID_PARAMETER;
    }

    *Tp = Body;
    return QUIC_STATUS_SUCCESS;
}

// ============================================================================
// quic_tls.h interface implementations
// ============================================================================

_IRQL_requires_max_(DISPATCH_LEVEL)
QUIC_TLS_PROVIDER
CxPlatTlsGetProvider(void)
{
    return QUIC_TLS_PROVIDER_SCHANNEL;
}

_IRQL_requires_max_(PASSIVE_LEVEL)
QUIC_STATUS
CxPlatTlsSecConfigCreate(
    _In_ const QUIC_CREDENTIAL_CONFIG* CredConfig,
    _In_ CXPLAT_TLS_CREDENTIAL_FLAGS TlsCredFlags,
    _In_ const CXPLAT_TLS_CALLBACKS* TlsCallbacks,
    _In_opt_ void* Context,
    _In_ CXPLAT_SEC_CONFIG_CREATE_COMPLETE_HANDLER CompletionHandler
    )
{
    UNREFERENCED_PARAMETER(TlsCredFlags);

    CXPLAT_SEC_CONFIG* SecConfig =
        CXPLAT_ALLOC_NONPAGED(sizeof(CXPLAT_SEC_CONFIG), QUIC_POOL_TLS_SECCONF);
    if (SecConfig == NULL) {
        CompletionHandler(CredConfig, Context, QUIC_STATUS_OUT_OF_MEMORY, NULL);
        return QUIC_STATUS_OUT_OF_MEMORY;
    }

    CxPlatZeroMemory(SecConfig, sizeof(*SecConfig));
    SecConfig->Flags = CredConfig->Flags;
    SecConfig->Callbacks = *TlsCallbacks;

    STUB_LOG("SecConfigCreate: Type=%u Flags=0x%x -> SUCCESS", (unsigned)CredConfig->Type, (unsigned)CredConfig->Flags);
    CompletionHandler(CredConfig, Context, QUIC_STATUS_SUCCESS, SecConfig);
    return QUIC_STATUS_SUCCESS;
}

_IRQL_requires_max_(PASSIVE_LEVEL)
void
CxPlatTlsSecConfigDelete(
    __drv_freesMem(ServerConfig) _Frees_ptr_ _In_
        CXPLAT_SEC_CONFIG* SecurityConfig
    )
{
    if (SecurityConfig != NULL) {
        CXPLAT_FREE(SecurityConfig, QUIC_POOL_TLS_SECCONF);
    }
}

_IRQL_requires_max_(PASSIVE_LEVEL)
QUIC_STATUS
CxPlatTlsSecConfigSetTicketKeys(
    _In_ CXPLAT_SEC_CONFIG* SecurityConfig,
    _In_reads_(KeyCount) QUIC_TICKET_KEY_CONFIG* KeyConfig,
    _In_ uint8_t KeyCount
    )
{
    UNREFERENCED_PARAMETER(SecurityConfig);
    UNREFERENCED_PARAMETER(KeyConfig);
    UNREFERENCED_PARAMETER(KeyCount);
    return QUIC_STATUS_SUCCESS;
}

_IRQL_requires_max_(PASSIVE_LEVEL)
QUIC_STATUS
CxPlatTlsInitialize(
    _In_ const CXPLAT_TLS_CONFIG* Config,
    _Inout_ CXPLAT_TLS_PROCESS_STATE* State,
    _Out_ CXPLAT_TLS** NewTlsContext
    )
{
    CXPLAT_TLS* TlsContext =
        CXPLAT_ALLOC_NONPAGED(sizeof(CXPLAT_TLS), QUIC_POOL_TLS_CTX);
    if (TlsContext == NULL) {
        return QUIC_STATUS_OUT_OF_MEMORY;
    }

    CxPlatZeroMemory(TlsContext, sizeof(*TlsContext));
    TlsContext->IsServer = Config->IsServer;
    TlsContext->Connection = Config->Connection;
    TlsContext->HkdfLabels = Config->HkdfLabels;
    TlsContext->SecConfig = Config->SecConfig;
    TlsContext->AlpnBuffer = Config->AlpnBuffer;
    TlsContext->AlpnBufferLength = Config->AlpnBufferLength;
    TlsContext->TlsSecrets = Config->TlsSecrets;
    TlsContext->LocalTPBuffer = Config->LocalTPBuffer;
    TlsContext->LocalTPLength = Config->LocalTPLength;

    State->NegotiatedAlpn = TlsContext->AlpnBuffer;

    STUB_LOG("TlsInitialize: IsServer=%d AlpnLen=%u TPLen=%u",
        (int)TlsContext->IsServer,
        (unsigned)TlsContext->AlpnBufferLength,
        (unsigned)TlsContext->LocalTPLength);

    *NewTlsContext = TlsContext;
    return QUIC_STATUS_SUCCESS;
}

_IRQL_requires_max_(PASSIVE_LEVEL)
void
CxPlatTlsUninitialize(
    _In_opt_ CXPLAT_TLS* TlsContext
    )
{
    if (TlsContext != NULL) {
        CXPLAT_FREE(TlsContext, QUIC_POOL_TLS_CTX);
    }
}

_IRQL_requires_max_(PASSIVE_LEVEL)
void
CxPlatTlsUpdateHkdfLabels(
    _In_ CXPLAT_TLS* TlsContext,
    _In_ const QUIC_HKDF_LABELS* const Labels
    )
{
    TlsContext->HkdfLabels = Labels;
}

// ============================================================================
// Main TLS data processing - implements the stub handshake state machine.
//
// QUIC core parses our output as real TLS messages before calling us back,
// so we must produce properly framed TLS handshake messages.
//
// Key progression:
//
//   Client:
//     Call 1 (initial): Write TLS ClientHello (Initial level)
//     Call 2 (recv ServerHello at Initial): Derive keys -> Handshake
//     Call 3 (recv Finished at Handshake): Send Finished, complete -> 1-RTT
//
//   Server:
//     Call 1 (recv ClientHello at Initial): Derive keys, send ServerHello
//            (Initial) + Finished (Handshake) -> Write=1-RTT, Read=Handshake
//     Call 2 (recv Finished at Handshake): Read=1-RTT, complete
//
// ============================================================================
_IRQL_requires_max_(PASSIVE_LEVEL)
CXPLAT_TLS_RESULT_FLAGS
CxPlatTlsProcessData(
    _In_ CXPLAT_TLS* TlsContext,
    _In_ CXPLAT_TLS_DATA_TYPE DataType,
    _In_reads_bytes_(*BufferLength)
        const uint8_t * Buffer,
    _Inout_ uint32_t * BufferLength,
    _Inout_ CXPLAT_TLS_PROCESS_STATE* State
    )
{
    CXPLAT_TLS_RESULT_FLAGS Result = 0;
    QUIC_STATUS Status;

    STUB_LOG("ProcessData ENTER: IsServer=%d DataType=%d InputLen=%u BufLen=%u BufTotal=%u FirstPayload=%d KeysDerived=%d Complete=%d",
        (int)TlsContext->IsServer,
        (int)DataType,
        (unsigned)*BufferLength,
        (unsigned)State->BufferLength,
        (unsigned)State->BufferTotalLength,
        (int)TlsContext->GeneratedFirstPayload,
        (int)TlsContext->KeysDerived,
        (int)TlsContext->HandshakeComplete);

    if (DataType == CXPLAT_TLS_TICKET_DATA) {
        STUB_LOG("  -> TICKET_DATA, ignoring");
        *BufferLength = 0;
        return 0;
    }

    // ================================================================
    // CLIENT FIRST CALL: Generate TLS ClientHello at Initial level.
    // ================================================================
    if (!TlsContext->GeneratedFirstPayload) {
        TlsContext->GeneratedFirstPayload = TRUE;

        if (!TlsContext->IsServer) {
            STUB_LOG("  CLIENT: Generating ClientHello (ALPN=%u bytes, TP=%u bytes)",
                (unsigned)TlsContext->AlpnBufferLength,
                (unsigned)TlsContext->LocalTPLength);

            Status = StubWriteTlsClientHello(
                TlsContext->AlpnBuffer,
                TlsContext->AlpnBufferLength,
                TlsContext->LocalTPBuffer,
                TlsContext->LocalTPLength,
                State);
            if (QUIC_FAILED(Status)) {
                STUB_LOG("  CLIENT: ClientHello FAILED 0x%x", (unsigned)Status);
                Result |= CXPLAT_TLS_RESULT_ERROR;
                State->AlertCode = CXPLAT_TLS_ALERT_CODE_INTERNAL_ERROR;
                *BufferLength = 0;
                return Result;
            }

            STUB_LOG("  CLIENT: ClientHello written, BufLen=%u BufTotal=%u -> DATA",
                (unsigned)State->BufferLength, (unsigned)State->BufferTotalLength);
            *BufferLength = 0;
            Result |= CXPLAT_TLS_RESULT_DATA;
            return Result;
        }
        STUB_LOG("  SERVER: First call, falling through to process ClientHello");
        // Server falls through to process the ClientHello.
    }

    //
    // Need input data for all subsequent calls.
    //
    if (*BufferLength == 0 || Buffer == NULL) {
        STUB_LOG("  No input data, returning 0");
        *BufferLength = 0;
        return 0;
    }

    //
    // Parse the TLS handshake message header.
    //
    uint8_t MsgType;
    const uint8_t* Body;
    uint32_t BodyLen;
    uint32_t Consumed;

    Status = StubParseTlsMessage(
        Buffer, *BufferLength,
        &MsgType, &Body, &BodyLen, &Consumed);
    if (QUIC_FAILED(Status)) {
        STUB_LOG("  PARSE FAILED: InputLen=%u first_bytes=[0x%02x 0x%02x 0x%02x 0x%02x]",
            (unsigned)*BufferLength,
            *BufferLength > 0 ? Buffer[0] : 0,
            *BufferLength > 1 ? Buffer[1] : 0,
            *BufferLength > 2 ? Buffer[2] : 0,
            *BufferLength > 3 ? Buffer[3] : 0);
        Result |= CXPLAT_TLS_RESULT_ERROR;
        State->AlertCode = CXPLAT_TLS_ALERT_CODE_HANDSHAKE_FAILURE;
        *BufferLength = 0;
        return Result;
    }

    STUB_LOG("  Parsed TLS msg: type=%u bodyLen=%u consumed=%u",
        (unsigned)MsgType, (unsigned)BodyLen, (unsigned)Consumed);
    *BufferLength = Consumed;

    // ================================================================
    // SERVER: Receive ClientHello -> derive keys, send response.
    //
    // The QUIC core has already parsed ALPN/TP from the ClientHello
    // (in QuicCryptoTlsReadInitial), so we don't need to re-parse them.
    // We just need to derive keys and write our response.
    // ================================================================
    if (TlsContext->IsServer && MsgType == TLS_HS_CLIENT_HELLO) {
        STUB_LOG("  SERVER: Got ClientHello, deriving keys...");

        //
        // Derive all keys (Handshake + 1-RTT).
        //
        Status = StubDeriveKeys(
            TlsContext->IsServer,
            TlsContext->HkdfLabels,
            State);
        if (QUIC_FAILED(Status)) {
            STUB_LOG("  SERVER: DeriveKeys FAILED 0x%x", (unsigned)Status);
            Result |= CXPLAT_TLS_RESULT_ERROR;
            State->AlertCode = CXPLAT_TLS_ALERT_CODE_INTERNAL_ERROR;
            return Result;
        }
        TlsContext->KeysDerived = TRUE;
        STUB_LOG("  SERVER: Keys derived OK");

        //
        // Write ServerHello at Initial level.
        //
        Status = StubWriteTlsServerHello(State);
        if (QUIC_FAILED(Status)) {
            STUB_LOG("  SERVER: ServerHello write FAILED 0x%x", (unsigned)Status);
            Result |= CXPLAT_TLS_RESULT_ERROR;
            State->AlertCode = CXPLAT_TLS_ALERT_CODE_INTERNAL_ERROR;
            return Result;
        }

        //
        // Mark: everything above is Initial, below is Handshake.
        //
        State->BufferOffsetHandshake = State->BufferTotalLength;
        STUB_LOG("  SERVER: ServerHello written, BufferOffsetHandshake=%u",
            (unsigned)State->BufferOffsetHandshake);

        //
        // Write Finished at Handshake level (carries server TP).
        //
        Status = StubWriteTlsFinished(
            TlsContext->AlpnBuffer,
            TlsContext->AlpnBufferLength,
            TlsContext->LocalTPBuffer,
            TlsContext->LocalTPLength,
            State);
        if (QUIC_FAILED(Status)) {
            STUB_LOG("  SERVER: Finished write FAILED 0x%x", (unsigned)Status);
            Result |= CXPLAT_TLS_RESULT_ERROR;
            State->AlertCode = CXPLAT_TLS_ALERT_CODE_INTERNAL_ERROR;
            return Result;
        }

        //
        // Mark: Handshake data ends here.
        //
        State->BufferOffset1Rtt = State->BufferTotalLength;
        STUB_LOG("  SERVER: Finished written, BufferOffset1Rtt=%u BufLen=%u BufTotal=%u",
            (unsigned)State->BufferOffset1Rtt,
            (unsigned)State->BufferLength,
            (unsigned)State->BufferTotalLength);

        //
        // Server: Write=1-RTT, Read=Handshake (waiting for client Finished).
        //
        State->WriteKey = QUIC_PACKET_KEY_1_RTT;
        State->ReadKey = QUIC_PACKET_KEY_HANDSHAKE;
        Result |= CXPLAT_TLS_RESULT_WRITE_KEY_UPDATED;
        Result |= CXPLAT_TLS_RESULT_READ_KEY_UPDATED;
        Result |= CXPLAT_TLS_RESULT_DATA;

        State->NegotiatedAlpn = TlsContext->AlpnBuffer;
        State->EarlyDataState = CXPLAT_TLS_EARLY_DATA_REJECTED;

        STUB_LOG("  SERVER: -> WriteKey=1RTT ReadKey=HS Result=0x%x", (unsigned)Result);
        return Result;
    }

    // ================================================================
    // SERVER: Receive client Finished -> complete handshake.
    // ================================================================
    if (TlsContext->IsServer && MsgType == TLS_HS_FINISHED) {
        STUB_LOG("  SERVER: Got client Finished -> handshake COMPLETE");

        State->ReadKey = QUIC_PACKET_KEY_1_RTT;
        Result |= CXPLAT_TLS_RESULT_READ_KEY_UPDATED;

        State->HandshakeComplete = TRUE;
        Result |= CXPLAT_TLS_RESULT_HANDSHAKE_COMPLETE;

        TlsContext->HandshakeComplete = TRUE;
        STUB_LOG("  SERVER: -> ReadKey=1RTT HANDSHAKE_COMPLETE Result=0x%x", (unsigned)Result);
        return Result;
    }

    // ================================================================
    // CLIENT: Receive ServerHello -> derive keys, advance to Handshake.
    // ================================================================
    if (!TlsContext->IsServer && MsgType == TLS_HS_SERVER_HELLO) {
        STUB_LOG("  CLIENT: Got ServerHello, deriving keys...");

        if (!TlsContext->KeysDerived) {
            Status = StubDeriveKeys(
                TlsContext->IsServer,
                TlsContext->HkdfLabels,
                State);
            if (QUIC_FAILED(Status)) {
                STUB_LOG("  CLIENT: DeriveKeys FAILED 0x%x", (unsigned)Status);
                Result |= CXPLAT_TLS_RESULT_ERROR;
                State->AlertCode = CXPLAT_TLS_ALERT_CODE_INTERNAL_ERROR;
                return Result;
            }
            TlsContext->KeysDerived = TRUE;
            STUB_LOG("  CLIENT: Keys derived OK");
        }

        //
        // Mark: all output so far (ClientHello) was Initial level.
        //
        State->BufferOffsetHandshake = State->BufferTotalLength;
        STUB_LOG("  CLIENT: BufferOffsetHandshake=%u", (unsigned)State->BufferOffsetHandshake);

        //
        // Advance to Handshake keys.
        //
        State->ReadKey = QUIC_PACKET_KEY_HANDSHAKE;
        State->WriteKey = QUIC_PACKET_KEY_HANDSHAKE;
        Result |= CXPLAT_TLS_RESULT_READ_KEY_UPDATED;
        Result |= CXPLAT_TLS_RESULT_WRITE_KEY_UPDATED;

        State->EarlyDataState = CXPLAT_TLS_EARLY_DATA_REJECTED;

        STUB_LOG("  CLIENT: -> ReadKey=HS WriteKey=HS Result=0x%x", (unsigned)Result);
        return Result;
    }

    // ================================================================
    // CLIENT: Receive server Finished (at Handshake level) ->
    //         deliver TP, send client Finished, complete.
    // ================================================================
    if (!TlsContext->IsServer && MsgType == TLS_HS_FINISHED &&
        TlsContext->KeysDerived && !TlsContext->HandshakeComplete) {
        STUB_LOG("  CLIENT: Got server Finished (bodyLen=%u)", (unsigned)BodyLen);

        //
        // Parse our stub payload from the Finished body.
        //
        const uint8_t* PeerAlpn;
        uint16_t PeerAlpnLen;
        const uint8_t* PeerTp;
        uint16_t PeerTpLen;

        Status = StubParseFinishedBody(
            Body, BodyLen,
            &PeerAlpn, &PeerAlpnLen, &PeerTp, &PeerTpLen);
        if (QUIC_FAILED(Status)) {
            STUB_LOG("  CLIENT: ParseFinishedBody FAILED 0x%x", (unsigned)Status);
            Result |= CXPLAT_TLS_RESULT_ERROR;
            State->AlertCode = CXPLAT_TLS_ALERT_CODE_HANDSHAKE_FAILURE;
            return Result;
        }
        STUB_LOG("  CLIENT: Peer ALPN=%u bytes, Peer TP=%u bytes",
            (unsigned)PeerAlpnLen, (unsigned)PeerTpLen);

        //
        // Deliver peer transport parameters.
        //
        if (!TlsContext->PeerTransportParamsReceived && PeerTpLen > 0) {
            TlsContext->PeerTransportParamsReceived = TRUE;
            STUB_LOG("  CLIENT: Delivering peer TP (%u bytes) via callback", (unsigned)PeerTpLen);
            if (!TlsContext->SecConfig->Callbacks.ReceiveTP(
                    TlsContext->Connection,
                    PeerTpLen,
                    PeerTp)) {
                STUB_LOG("  CLIENT: ReceiveTP callback returned FALSE!");
                Result |= CXPLAT_TLS_RESULT_ERROR;
                State->AlertCode = CXPLAT_TLS_ALERT_CODE_INTERNAL_ERROR;
                return Result;
            }
            STUB_LOG("  CLIENT: ReceiveTP callback OK");
        }

        //
        // Write client Finished at Handshake level (empty).
        //
        Status = StubWriteTlsFinishedEmpty(State);
        if (QUIC_FAILED(Status)) {
            STUB_LOG("  CLIENT: Empty Finished write FAILED 0x%x", (unsigned)Status);
            Result |= CXPLAT_TLS_RESULT_ERROR;
            State->AlertCode = CXPLAT_TLS_ALERT_CODE_INTERNAL_ERROR;
            return Result;
        }

        //
        // Mark: Handshake data ends here.
        //
        State->BufferOffset1Rtt = State->BufferTotalLength;
        STUB_LOG("  CLIENT: BufferOffset1Rtt=%u BufLen=%u BufTotal=%u",
            (unsigned)State->BufferOffset1Rtt,
            (unsigned)State->BufferLength,
            (unsigned)State->BufferTotalLength);

        //
        // Advance to 1-RTT, handshake complete.
        //
        State->ReadKey = QUIC_PACKET_KEY_1_RTT;
        State->WriteKey = QUIC_PACKET_KEY_1_RTT;
        Result |= CXPLAT_TLS_RESULT_READ_KEY_UPDATED;
        Result |= CXPLAT_TLS_RESULT_WRITE_KEY_UPDATED;

        State->HandshakeComplete = TRUE;
        Result |= CXPLAT_TLS_RESULT_HANDSHAKE_COMPLETE;
        Result |= CXPLAT_TLS_RESULT_DATA;

        TlsContext->HandshakeComplete = TRUE;
        State->NegotiatedAlpn = TlsContext->AlpnBuffer;

        STUB_LOG("  CLIENT: -> ReadKey=1RTT WriteKey=1RTT HANDSHAKE_COMPLETE Result=0x%x", (unsigned)Result);
        return Result;
    }

    //
    // Unexpected message - ignore.
    //
    STUB_LOG("  UNEXPECTED: IsServer=%d MsgType=%u KeysDerived=%d Complete=%d -> IGNORED",
        (int)TlsContext->IsServer, (unsigned)MsgType,
        (int)TlsContext->KeysDerived, (int)TlsContext->HandshakeComplete);
    *BufferLength = 0;
    return 0;
}

_IRQL_requires_max_(PASSIVE_LEVEL)
QUIC_STATUS
CxPlatSecConfigParamSet(
    _In_ CXPLAT_SEC_CONFIG* SecurityConfig,
    _In_ uint32_t Param,
    _In_ uint32_t BufferLength,
    _In_reads_bytes_(BufferLength) const void* Buffer
    )
{
    UNREFERENCED_PARAMETER(SecurityConfig);
    UNREFERENCED_PARAMETER(Param);
    UNREFERENCED_PARAMETER(BufferLength);
    UNREFERENCED_PARAMETER(Buffer);
    return QUIC_STATUS_NOT_SUPPORTED;
}

_IRQL_requires_max_(PASSIVE_LEVEL)
QUIC_STATUS
CxPlatSecConfigParamGet(
    _In_ CXPLAT_SEC_CONFIG* SecurityConfig,
    _In_ uint32_t Param,
    _Inout_ uint32_t* BufferLength,
    _Inout_updates_bytes_opt_(*BufferLength) void* Buffer
    )
{
    UNREFERENCED_PARAMETER(SecurityConfig);
    UNREFERENCED_PARAMETER(Param);
    UNREFERENCED_PARAMETER(BufferLength);
    UNREFERENCED_PARAMETER(Buffer);
    return QUIC_STATUS_NOT_SUPPORTED;
}

_IRQL_requires_max_(PASSIVE_LEVEL)
QUIC_STATUS
CxPlatTlsParamSet(
    _In_ CXPLAT_TLS* TlsContext,
    _In_ uint32_t Param,
    _In_ uint32_t BufferLength,
    _In_reads_bytes_(BufferLength) const void* Buffer
    )
{
    UNREFERENCED_PARAMETER(TlsContext);
    UNREFERENCED_PARAMETER(Param);
    UNREFERENCED_PARAMETER(BufferLength);
    UNREFERENCED_PARAMETER(Buffer);
    return QUIC_STATUS_NOT_SUPPORTED;
}

_IRQL_requires_max_(PASSIVE_LEVEL)
QUIC_STATUS
CxPlatTlsParamGet(
    _In_ CXPLAT_TLS* TlsContext,
    _In_ uint32_t Param,
    _Inout_ uint32_t* BufferLength,
    _Inout_updates_bytes_opt_(*BufferLength) void* Buffer
    )
{
    UNREFERENCED_PARAMETER(TlsContext);
    UNREFERENCED_PARAMETER(Param);
    UNREFERENCED_PARAMETER(BufferLength);
    UNREFERENCED_PARAMETER(Buffer);
    return QUIC_STATUS_NOT_SUPPORTED;
}

_Success_(return==TRUE)
BOOLEAN
QuicTlsPopulateOffloadKeys(
    _Inout_ CXPLAT_TLS* TlsContext,
    _In_ const QUIC_PACKET_KEY* const PacketKey,
    _In_z_ const char* const SecretName,
    _Inout_ CXPLAT_QEO_CONNECTION* Offload
    )
{
    UNREFERENCED_PARAMETER(TlsContext);
    UNREFERENCED_PARAMETER(PacketKey);
    UNREFERENCED_PARAMETER(SecretName);
    UNREFERENCED_PARAMETER(Offload);
    return FALSE;
}

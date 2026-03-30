/*++

    TLS Stub Test - echo server + benchmark client for tls_stub.c

    Build with:
      cmake -DQUIC_TLS_LIB=stub -DQUIC_API_ENABLE_INSECURE_FEATURES=ON ...

    Usage:
      sample_stub_test.exe -server
      sample_stub_test.exe -client -target:hostname

    Server echoes all received data. Client connects, runs a 10-second
    round-trip benchmark (4280-byte payload, simulating 1-cmem ReadScatter),
    prints per-second stats, then exits.

--*/

#define _CRT_SECURE_NO_WARNINGS 1
#define QUIC_API_ENABLE_INSECURE_FEATURES 1
#define QUIC_API_ENABLE_PREVIEW_FEATURES 1

#ifdef _WIN32
#pragma warning(disable:5105)
#include <windows.h>
#endif
#include "msquic.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef UNREFERENCED_PARAMETER
#define UNREFERENCED_PARAMETER(P) (void)(P)
#endif

const QUIC_REGISTRATION_CONFIG RegConfig = { "stub_test", QUIC_EXECUTION_PROFILE_LOW_LATENCY };
const QUIC_BUFFER Alpn = { sizeof("sample") - 1, (uint8_t*)"sample" };
const uint16_t UdpPort = 4567;
const uint64_t IdleTimeoutMs = 30000;

// 1 cmem response size: ~56 (LEECHRPC_MSG_BIN) + 128 (MEM_SCATTER) + 4096 (page) = 4280
#define BENCH_PAYLOAD   4280
#define BENCH_SECONDS   10

const QUIC_API_TABLE* MsQuic;
HQUIC Registration;
HQUIC Configuration;

BOOLEAN
DisableEncryption(
    _In_ HQUIC Connection
    )
{
    BOOLEAN Value = TRUE;
    QUIC_STATUS Status =
        MsQuic->SetParam(
            Connection,
            QUIC_PARAM_CONN_DISABLE_1RTT_ENCRYPTION,
            sizeof(Value),
            &Value);
    if (QUIC_FAILED(Status)) {
        printf("Failed to disable 1-RTT encryption, 0x%x!\n", Status);
        return FALSE;
    }
    return TRUE;
}

// ============================================================================
// Server  (echo: every RECEIVE immediately sent back)
// ============================================================================

_IRQL_requires_max_(DISPATCH_LEVEL)
_Function_class_(QUIC_STREAM_CALLBACK)
QUIC_STATUS
QUIC_API
ServerStreamCallback(
    _In_ HQUIC Stream,
    _In_opt_ void* Context,
    _Inout_ QUIC_STREAM_EVENT* Event
    )
{
    UNREFERENCED_PARAMETER(Context);
    switch (Event->Type) {
    case QUIC_STREAM_EVENT_SEND_COMPLETE:
        free(Event->SEND_COMPLETE.ClientContext);
        break;
    case QUIC_STREAM_EVENT_RECEIVE: {
        uint32_t totalLen = (uint32_t)Event->RECEIVE.TotalBufferLength;
        uint8_t* raw = (uint8_t*)malloc(sizeof(QUIC_BUFFER) + totalLen);
        if (raw) {
            QUIC_BUFFER* buf = (QUIC_BUFFER*)raw;
            buf->Buffer = raw + sizeof(QUIC_BUFFER);
            buf->Length = totalLen;
            uint32_t off = 0;
            for (uint32_t i = 0; i < Event->RECEIVE.BufferCount; i++) {
                memcpy(buf->Buffer + off,
                       Event->RECEIVE.Buffers[i].Buffer,
                       Event->RECEIVE.Buffers[i].Length);
                off += Event->RECEIVE.Buffers[i].Length;
            }
            QUIC_STATUS s = MsQuic->StreamSend(Stream, buf, 1, QUIC_SEND_FLAG_NONE, raw);
            if (QUIC_FAILED(s)) { free(raw); }
        }
        break;
    }
    case QUIC_STREAM_EVENT_PEER_SEND_SHUTDOWN:
        MsQuic->StreamShutdown(Stream, QUIC_STREAM_SHUTDOWN_FLAG_GRACEFUL, 0);
        break;
    case QUIC_STREAM_EVENT_PEER_SEND_ABORTED:
        MsQuic->StreamShutdown(Stream, QUIC_STREAM_SHUTDOWN_FLAG_ABORT, 0);
        break;
    case QUIC_STREAM_EVENT_SHUTDOWN_COMPLETE:
        MsQuic->StreamClose(Stream);
        break;
    default:
        break;
    }
    return QUIC_STATUS_SUCCESS;
}

_IRQL_requires_max_(DISPATCH_LEVEL)
_Function_class_(QUIC_CONNECTION_CALLBACK)
QUIC_STATUS
QUIC_API
ServerConnectionCallback(
    _In_ HQUIC Connection,
    _In_opt_ void* Context,
    _Inout_ QUIC_CONNECTION_EVENT* Event
    )
{
    UNREFERENCED_PARAMETER(Context);
    switch (Event->Type) {
    case QUIC_CONNECTION_EVENT_CONNECTED:
        printf("[server] Client connected\n");
        break;
    case QUIC_CONNECTION_EVENT_SHUTDOWN_INITIATED_BY_TRANSPORT:
        if (Event->SHUTDOWN_INITIATED_BY_TRANSPORT.Status != QUIC_STATUS_CONNECTION_IDLE) {
            printf("[server] Transport shutdown: 0x%x\n",
                Event->SHUTDOWN_INITIATED_BY_TRANSPORT.Status);
        }
        break;
    case QUIC_CONNECTION_EVENT_SHUTDOWN_COMPLETE:
        printf("[server] Client disconnected\n");
        MsQuic->ConnectionClose(Connection);
        break;
    case QUIC_CONNECTION_EVENT_PEER_STREAM_STARTED:
        MsQuic->SetCallbackHandler(Event->PEER_STREAM_STARTED.Stream, (void*)ServerStreamCallback, NULL);
        break;
    default:
        break;
    }
    return QUIC_STATUS_SUCCESS;
}

_IRQL_requires_max_(PASSIVE_LEVEL)
_Function_class_(QUIC_LISTENER_CALLBACK)
QUIC_STATUS
QUIC_API
ServerListenerCallback(
    _In_ HQUIC Listener,
    _In_opt_ void* Context,
    _Inout_ QUIC_LISTENER_EVENT* Event
    )
{
    UNREFERENCED_PARAMETER(Listener);
    UNREFERENCED_PARAMETER(Context);
    QUIC_STATUS Status = QUIC_STATUS_NOT_SUPPORTED;
    switch (Event->Type) {
    case QUIC_LISTENER_EVENT_NEW_CONNECTION:
        MsQuic->SetCallbackHandler(Event->NEW_CONNECTION.Connection, (void*)ServerConnectionCallback, NULL);
        DisableEncryption(Event->NEW_CONNECTION.Connection);
        Status = MsQuic->ConnectionSetConfiguration(Event->NEW_CONNECTION.Connection, Configuration);
        break;
    default:
        break;
    }
    return Status;
}

void
RunServer(void)
{
    QUIC_STATUS Status;
    HQUIC Listener = NULL;
    QUIC_SETTINGS Settings = {0};
    QUIC_CREDENTIAL_CONFIG CredConfig;

    Settings.IdleTimeoutMs = IdleTimeoutMs;
    Settings.IsSet.IdleTimeoutMs = TRUE;
    Settings.PeerBidiStreamCount = 1;
    Settings.IsSet.PeerBidiStreamCount = TRUE;

    memset(&CredConfig, 0, sizeof(CredConfig));
    CredConfig.Type = QUIC_CREDENTIAL_TYPE_NONE;
    CredConfig.Flags = QUIC_CREDENTIAL_FLAG_NO_CERTIFICATE_VALIDATION;

    if (QUIC_FAILED(Status = MsQuic->ConfigurationOpen(Registration, &Alpn, 1, &Settings, sizeof(Settings), NULL, &Configuration))) {
        printf("ConfigurationOpen failed, 0x%x!\n", Status); return;
    }
    if (QUIC_FAILED(Status = MsQuic->ConfigurationLoadCredential(Configuration, &CredConfig))) {
        printf("ConfigurationLoadCredential failed, 0x%x!\n", Status); return;
    }

    QUIC_ADDR Address = {0};
    QuicAddrSetFamily(&Address, QUIC_ADDRESS_FAMILY_UNSPEC);
    QuicAddrSetPort(&Address, UdpPort);

    if (QUIC_FAILED(Status = MsQuic->ListenerOpen(Registration, ServerListenerCallback, NULL, &Listener))) {
        printf("ListenerOpen failed, 0x%x!\n", Status); return;
    }
    if (QUIC_FAILED(Status = MsQuic->ListenerStart(Listener, &Alpn, 1, &Address))) {
        printf("ListenerStart failed, 0x%x!\n", Status);
        MsQuic->ListenerClose(Listener);
        return;
    }

    printf("Echo server on port %u. Press Enter to exit.\n", UdpPort);
    (void)getchar();
    MsQuic->ListenerClose(Listener);
}

// ============================================================================
// Client: connect + 10-second benchmark
// ============================================================================

typedef struct _BENCH_CTX {
    HANDLE hRecvEvent;
    HANDLE hSendEvent;
    HANDLE hConnEvent;
    volatile int connected;
} BENCH_CTX;

static void BenchCtxInit(BENCH_CTX* c) {
    memset(c, 0, sizeof(*c));
    c->hRecvEvent = CreateEventA(NULL, FALSE, FALSE, NULL);
    c->hSendEvent = CreateEventA(NULL, FALSE, FALSE, NULL);
    c->hConnEvent = CreateEventA(NULL, FALSE, FALSE, NULL);
}

static void BenchCtxFree(BENCH_CTX* c) {
    if (c->hRecvEvent) CloseHandle(c->hRecvEvent);
    if (c->hSendEvent) CloseHandle(c->hSendEvent);
    if (c->hConnEvent) CloseHandle(c->hConnEvent);
}

_IRQL_requires_max_(DISPATCH_LEVEL)
_Function_class_(QUIC_STREAM_CALLBACK)
QUIC_STATUS
QUIC_API
BenchStreamCallback(
    _In_ HQUIC Stream,
    _In_opt_ void* Context,
    _Inout_ QUIC_STREAM_EVENT* Event
    )
{
    BENCH_CTX* ctx = (BENCH_CTX*)Context;
    UNREFERENCED_PARAMETER(Stream);
    switch (Event->Type) {
    case QUIC_STREAM_EVENT_SEND_COMPLETE:
        free(Event->SEND_COMPLETE.ClientContext);
        SetEvent(ctx->hSendEvent);
        break;
    case QUIC_STREAM_EVENT_RECEIVE:
        SetEvent(ctx->hRecvEvent);
        break;
    case QUIC_STREAM_EVENT_SHUTDOWN_COMPLETE:
        if (!Event->SHUTDOWN_COMPLETE.AppCloseInProgress) {
            MsQuic->StreamClose(Stream);
        }
        break;
    default:
        break;
    }
    return QUIC_STATUS_SUCCESS;
}

_IRQL_requires_max_(DISPATCH_LEVEL)
_Function_class_(QUIC_CONNECTION_CALLBACK)
QUIC_STATUS
QUIC_API
BenchConnectionCallback(
    _In_ HQUIC Connection,
    _In_opt_ void* Context,
    _Inout_ QUIC_CONNECTION_EVENT* Event
    )
{
    BENCH_CTX* ctx = (BENCH_CTX*)Context;
    UNREFERENCED_PARAMETER(Connection);
    switch (Event->Type) {
    case QUIC_CONNECTION_EVENT_CONNECTED:
        ctx->connected = 1;
        SetEvent(ctx->hConnEvent);
        break;
    case QUIC_CONNECTION_EVENT_SHUTDOWN_INITIATED_BY_TRANSPORT:
        ctx->connected = 0;
        SetEvent(ctx->hConnEvent);
        SetEvent(ctx->hRecvEvent);
        break;
    case QUIC_CONNECTION_EVENT_SHUTDOWN_COMPLETE:
        if (!Event->SHUTDOWN_COMPLETE.AppCloseInProgress) {
            MsQuic->ConnectionClose(Connection);
        }
        break;
    default:
        break;
    }
    return QUIC_STATUS_SUCCESS;
}

void
RunClient(
    _In_ const char* Target
    )
{
    QUIC_STATUS Status;
    HQUIC Connection = NULL;
    HQUIC Stream = NULL;
    BENCH_CTX bench;
    QUIC_SETTINGS Settings = {0};
    QUIC_CREDENTIAL_CONFIG CredConfig;

    BenchCtxInit(&bench);

    Settings.IdleTimeoutMs = IdleTimeoutMs;
    Settings.IsSet.IdleTimeoutMs = TRUE;

    memset(&CredConfig, 0, sizeof(CredConfig));
    CredConfig.Type = QUIC_CREDENTIAL_TYPE_NONE;
    CredConfig.Flags = QUIC_CREDENTIAL_FLAG_CLIENT | QUIC_CREDENTIAL_FLAG_NO_CERTIFICATE_VALIDATION;

    if (QUIC_FAILED(Status = MsQuic->ConfigurationOpen(Registration, &Alpn, 1, &Settings, sizeof(Settings), NULL, &Configuration))) {
        printf("ConfigurationOpen failed, 0x%x!\n", Status); goto Cleanup;
    }
    if (QUIC_FAILED(Status = MsQuic->ConfigurationLoadCredential(Configuration, &CredConfig))) {
        printf("ConfigurationLoadCredential failed, 0x%x!\n", Status); goto Cleanup;
    }

    if (QUIC_FAILED(Status = MsQuic->ConnectionOpen(Registration, BenchConnectionCallback, &bench, &Connection))) {
        printf("ConnectionOpen failed, 0x%x!\n", Status); goto Cleanup;
    }
    DisableEncryption(Connection);

    printf("Connecting to %s:%u ...\n", Target, UdpPort);
    if (QUIC_FAILED(Status = MsQuic->ConnectionStart(Connection, Configuration, QUIC_ADDRESS_FAMILY_UNSPEC, Target, UdpPort))) {
        printf("ConnectionStart failed, 0x%x!\n", Status); goto Cleanup;
    }

    if (WaitForSingleObject(bench.hConnEvent, 10000) != WAIT_OBJECT_0 || !bench.connected) {
        printf("Connection timeout!\n"); goto Cleanup;
    }
    printf("Connected. Payload=%u bytes, duration=%u seconds.\n\n", BENCH_PAYLOAD, BENCH_SECONDS);

    if (QUIC_FAILED(Status = MsQuic->StreamOpen(Connection, QUIC_STREAM_OPEN_FLAG_NONE, BenchStreamCallback, &bench, &Stream))) {
        printf("StreamOpen failed, 0x%x!\n", Status); goto Cleanup;
    }
    if (QUIC_FAILED(Status = MsQuic->StreamStart(Stream, QUIC_STREAM_START_FLAG_NONE))) {
        printf("StreamStart failed, 0x%x!\n", Status);
        MsQuic->StreamClose(Stream); Stream = NULL; goto Cleanup;
    }

    // === 10-second benchmark, print per-second stats ===
    {
        LARGE_INTEGER freq, tTotal, tSec, tNow;
        uint32_t cTotal = 0, cFail = 0;
        QueryPerformanceFrequency(&freq);

        printf(" Sec | Calls/s |  RTT(us) | Throughput\n");
        printf("-----|---------|----------|----------\n");

        QueryPerformanceCounter(&tTotal);

        for (int sec = 1; sec <= BENCH_SECONDS && bench.connected; sec++) {
            uint32_t cThisSec = 0;
            QueryPerformanceCounter(&tSec);

            while (bench.connected) {
                // Alloc send buffer (freed by SEND_COMPLETE)
                uint8_t* raw = (uint8_t*)malloc(sizeof(QUIC_BUFFER) + BENCH_PAYLOAD);
                if (!raw) { cFail++; break; }
                QUIC_BUFFER* buf = (QUIC_BUFFER*)raw;
                buf->Buffer = raw + sizeof(QUIC_BUFFER);
                buf->Length = BENCH_PAYLOAD;
                memset(buf->Buffer, 0xAA, BENCH_PAYLOAD);

                Status = MsQuic->StreamSend(Stream, buf, 1, QUIC_SEND_FLAG_NONE, raw);
                if (QUIC_FAILED(Status)) { free(raw); cFail++; break; }

                if (WaitForSingleObject(bench.hSendEvent, 5000) != WAIT_OBJECT_0) { cFail++; break; }
                if (WaitForSingleObject(bench.hRecvEvent, 5000) != WAIT_OBJECT_0) { cFail++; break; }

                cThisSec++;

                QueryPerformanceCounter(&tNow);
                if (tNow.QuadPart - tSec.QuadPart >= freq.QuadPart) break;
            }

            QueryPerformanceCounter(&tNow);
            double secMs = (double)(tNow.QuadPart - tSec.QuadPart) * 1000.0 / freq.QuadPart;
            double rttUs = (cThisSec > 0) ? (secMs * 1000.0 / cThisSec) : 0;
            double mbps = (cThisSec > 0) ? ((double)cThisSec * BENCH_PAYLOAD * 2.0 / 1024.0 / 1024.0 / (secMs / 1000.0)) : 0;

            printf(" %3d | %7u | %8.0f | %6.2f MB/s\n", sec, cThisSec, rttUs, mbps);
            cTotal += cThisSec;
        }

        QueryPerformanceCounter(&tNow);
        double totalMs = (double)(tNow.QuadPart - tTotal.QuadPart) * 1000.0 / freq.QuadPart;
        double avgRtt = (cTotal > 0) ? (totalMs * 1000.0 / cTotal) : 0;
        double avgMbps = (cTotal > 0) ? ((double)cTotal * BENCH_PAYLOAD * 2.0 / 1024.0 / 1024.0 / (totalMs / 1000.0)) : 0;

        printf("-----|---------|----------|----------\n");
        printf(" AVG | %7u | %8.0f | %6.2f MB/s  (total=%u, fail=%u, %.1fs)\n",
               (uint32_t)(cTotal * 1000.0 / totalMs), avgRtt, avgMbps, cTotal, cFail, totalMs / 1000.0);
    }

    MsQuic->StreamShutdown(Stream, QUIC_STREAM_SHUTDOWN_FLAG_GRACEFUL, 0);
    Stream = NULL;

Cleanup:
    if (Stream) MsQuic->StreamShutdown(Stream, QUIC_STREAM_SHUTDOWN_FLAG_ABORT, 0);
    if (Connection) {
        MsQuic->ConnectionShutdown(Connection, QUIC_CONNECTION_SHUTDOWN_FLAG_NONE, 0);
        MsQuic->ConnectionClose(Connection);
    }
    BenchCtxFree(&bench);
}

// ============================================================================
// Main
// ============================================================================

BOOLEAN
GetFlag(
    _In_ int argc,
    _In_reads_(argc) _Null_terminated_ char* argv[],
    _In_z_ const char* name
    )
{
    const size_t nameLen = strlen(name);
    for (int i = 0; i < argc; i++) {
        if (_strnicmp(argv[i] + 1, name, nameLen) == 0
            && strlen(argv[i]) == nameLen + 1) {
            return TRUE;
        }
    }
    return FALSE;
}

_Ret_maybenull_ _Null_terminated_ const char*
GetValue(
    _In_ int argc,
    _In_reads_(argc) _Null_terminated_ char* argv[],
    _In_z_ const char* name
    )
{
    const size_t nameLen = strlen(name);
    for (int i = 0; i < argc; i++) {
        if (_strnicmp(argv[i] + 1, name, nameLen) == 0
            && strlen(argv[i]) > 1 + nameLen + 1
            && *(argv[i] + 1 + nameLen) == ':') {
            return argv[i] + 1 + nameLen + 1;
        }
    }
    return NULL;
}

int
QUIC_MAIN_EXPORT
main(
    _In_ int argc,
    _In_reads_(argc) _Null_terminated_ char* argv[]
    )
{
    QUIC_STATUS Status = QUIC_STATUS_SUCCESS;

    if (QUIC_FAILED(Status = MsQuicOpen2(&MsQuic))) {
        printf("MsQuicOpen2 failed, 0x%x!\n", Status);
        goto Error;
    }
    if (QUIC_FAILED(Status = MsQuic->RegistrationOpen(&RegConfig, &Registration))) {
        printf("RegistrationOpen failed, 0x%x!\n", Status);
        goto Error;
    }

    if (GetFlag(argc, argv, "server")) {
        RunServer();
    } else if (GetFlag(argc, argv, "client")) {
        const char* Target = GetValue(argc, argv, "target");
        if (!Target) Target = "localhost";
        RunClient(Target);
    } else {
        printf("Usage:\n");
        printf("  sample_stub_test.exe -server\n");
        printf("  sample_stub_test.exe -client -target:hostname\n");
    }

Error:
    if (MsQuic) {
        if (Configuration) MsQuic->ConfigurationClose(Configuration);
        if (Registration) MsQuic->RegistrationClose(Registration);
        MsQuicClose(MsQuic);
    }
    return (int)Status;
}

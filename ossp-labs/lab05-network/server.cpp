#include "common.h"
#include <atomic>

std::atomic<bool> running{true};

BOOL WINAPI onConsoleEvent(DWORD) {
    running = false;
    return TRUE;
}

int main(int argc, char* argv[]) {
    std::string host;
    int port, id, drop, corrupt;
    sockaddr_in addr;
    try {
        auto args = parseArgs(argc, argv);
        id = getInt(args, "id", 1, 0, 999);
        host = args.count("host") ? args["host"] : "127.0.0.1";
        port = getInt(args, "port", 20000 + id, 20000, 29999);
        // Тестовые режимы для демонстрации ошибок
        drop = getInt(args, "drop", 0, 0, 1000000);       // не отвечать на каждую N-ю
        corrupt = getInt(args, "corrupt", 0, 0, 1000000); // исказить каждую N-ю
        addr = makeAddress(host, port);
    } catch (const std::exception& e) {
        std::cerr << "Argument error: " << e.what() << "\n";
        return 1;
    }
    logFile.open("server.log", std::ios::app);

    WSADATA wsa;
    int rc = WSAStartup(MAKEWORD(2, 2), &wsa);
    if (rc != 0) { logWsaError("WSAStartup", rc); return 1; }

    SOCKET sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock == INVALID_SOCKET) {
        logWsaError("socket");
        WSACleanup();
        return 1;
    }

    // Не даём другому процессу занять тот же порт
    BOOL exclusive = TRUE;
    setsockopt(sock, SOL_SOCKET, SO_EXCLUSIVEADDRUSE,
               reinterpret_cast<const char*>(&exclusive), sizeof(exclusive));
    // Тайм-аут приёма, чтобы цикл мог заметить Ctrl+C
    DWORD timeoutMs = 500;
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO,
               reinterpret_cast<const char*>(&timeoutMs), sizeof(timeoutMs));

    if (bind(sock, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR) {
        logWsaError("bind");
        closesocket(sock);
        WSACleanup();
        return 1;
    }

    SetConsoleCtrlHandler(onConsoleEvent, TRUE);
    logMsg("SERVER START id=" + std::to_string(id) + " address=" + host +
           " port=" + std::to_string(port));

    static char buffer[65536];
    long long received = 0, sent = 0, dropped = 0, errors = 0;

    while (running) {
        sockaddr_in client{};
        int clientLen = sizeof(client);
        int size = recvfrom(sock, buffer, sizeof(buffer), 0,
                            reinterpret_cast<sockaddr*>(&client), &clientLen);
        if (size == SOCKET_ERROR) {
            int err = WSAGetLastError();
            if (err == WSAETIMEDOUT) continue;
            ++errors;
            // Клиент закрылся раньше, чем получил ответ.
            logWsaError("recvfrom", err);
            continue;
        }

        ++received;
        std::string info = "#" + std::to_string(received) + " peer=" +
                           addressToString(client) + " size=" + std::to_string(size);
        logMsg("RECV " + info);

        if (drop > 0 && received % drop == 0) {
            ++dropped;
            logMsg("DROP " + info + " (test mode)");
            continue;
        }
        if (corrupt > 0 && received % corrupt == 0 && size > 0) {
            buffer[size - 1] ^= 0x01;
            logMsg("CORRUPT " + info + " (test mode)");
        }

        // те же байты и та же длина тому же отправителю
        if (sendto(sock, buffer, size, 0,
                   reinterpret_cast<sockaddr*>(&client), clientLen) == SOCKET_ERROR) {
            ++errors;
            logWsaError("sendto");
            continue;
        }
        ++sent;
        logMsg("SEND " + info + " status=OK");
    }

    logMsg("SERVER STOP received=" + std::to_string(received) +
           " sent=" + std::to_string(sent) + " dropped=" + std::to_string(dropped) +
           " errors=" + std::to_string(errors));
    closesocket(sock);
    WSACleanup();
    return 0;
}

#include "common.h"
#include <cstring>
#include <random>
#include <vector>

// Текущее время в миллисекундах
double nowMs() {
    LARGE_INTEGER freq, counter;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&counter);
    return counter.QuadPart * 1000.0 / freq.QuadPart;
}

int main(int argc, char* argv[]) {
    std::string host;
    int port, id, size, count, timeout, seed;
    sockaddr_in server;
    try {
        auto args = parseArgs(argc, argv);
        id = getInt(args, "id", 1, 0, 999);
        host = args.count("host") ? args["host"] : "127.0.0.1";
        port = getInt(args, "port", 20000 + id, 20000, 29999);
        // Только для демонстрации ошибки
        size = getInt(args, "size", 64, 5, 70000);
        count = getInt(args, "count", 100, 1, 100000);
        timeout = getInt(args, "timeout", 1000, 1, 60000);
        seed = getInt(args, "seed", 1000 + id * 97, 0, 1000000);
        server = makeAddress(host, port);
    } catch (const std::exception& e) {
        std::cerr << "Argument error: " << e.what() << "\n";
        return 1;
    }
    logFile.open("client_" + std::to_string(id) + ".log", std::ios::app);

    WSADATA wsa;
    int rc = WSAStartup(MAKEWORD(2, 2), &wsa);
    if (rc != 0) { logWsaError("WSAStartup", rc); return 1; }

    SOCKET sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock == INVALID_SOCKET) {
        logWsaError("socket");
        WSACleanup();
        return 1;
    }
    // connect для UDP не устанавливает соединение, а запоминает адрес сервера
    if (connect(sock, reinterpret_cast<sockaddr*>(&server), sizeof(server)) == SOCKET_ERROR) {
        logWsaError("connect");
        closesocket(sock);
        WSACleanup();
        return 1;
    }

    logMsg("CLIENT START id=" + std::to_string(id) + " server=" + addressToString(server) +
           " size=" + std::to_string(size) + " count=" + std::to_string(count) +
           " timeout=" + std::to_string(timeout) + " seed=" + std::to_string(seed));

    std::mt19937 random(seed);
    std::vector<char> request(size);
    static char reply[65536];

    int sent = 0, received = 0, matched = 0, mismatched = 0, timeouts = 0, errors = 0;
    double rttSum = 0, rttMin = 1e18, rttMax = 0;
    double start = nowMs();

    for (int i = 1; i <= count; ++i) {
        // Первые 4 байта номер запроса, остальное данные
        u_long number = htonl(i);
        std::memcpy(request.data(), &number, 4);
        for (int j = 4; j < size; ++j) request[j] = static_cast<char>(random() & 0xFF);
        std::string reqId = "requestId=" + std::to_string(i);

        double sendTime = nowMs();
        if (send(sock, request.data(), size, 0) == SOCKET_ERROR) {
            ++errors;
            logWsaError("send " + reqId);
            continue;
        }
        ++sent;

        // Ожидание ответа до таймаута
        while (true) {
            double left = timeout - (nowMs() - sendTime);
            if (left <= 0) {
                ++timeouts;
                logMsg("TIMEOUT " + reqId);
                break;
            }
            fd_set readSet;
            FD_ZERO(&readSet);
            FD_SET(sock, &readSet);
            long us = static_cast<long>(left * 1000);
            timeval tv{us / 1000000, us % 1000000};

            int ready = select(0, &readSet, nullptr, nullptr, &tv);
            if (ready == 0) continue;
            if (ready == SOCKET_ERROR) {
                ++errors;
                logWsaError("select " + reqId);
                break;
            }
            int n = recv(sock, reply, sizeof(reply), 0);
            if (n == SOCKET_ERROR) {
                ++errors;
                logWsaError("recv " + reqId);
                break;
            }
            double rtt = nowMs() - sendTime;

            u_long replyNumber = 0;
            if (n >= 4) std::memcpy(&replyNumber, reply, 4);
            if (n >= 4 && replyNumber != number) {
                logMsg("STALE reply ignored number=" + std::to_string(ntohl(replyNumber)));
                continue; // опоздавший ответ на предыдущий запрос
            }

            ++received;
            rttSum += rtt;
            if (rtt < rttMin) rttMin = rtt;
            if (rtt > rttMax) rttMax = rtt;

            bool same = n == size && std::memcmp(request.data(), reply, size) == 0;
            if (same) ++matched; else ++mismatched;
            logMsg("RECV " + reqId + " size=" + std::to_string(n) +
                   " rtt_ms=" + std::to_string(rtt) +
                   (same ? " status=OK" : " status=DATA_MISMATCH"));
            break;
        }
    }

    double totalMs = nowMs() - start;
    double rttAvg = received ? rttSum / received : 0;
    if (!received) rttMin = 0;
    long long bytesSent = static_cast<long long>(sent) * size;
    long long bytesReceived = static_cast<long long>(received) * size;
    double kbps = totalMs > 0 ? (bytesSent + bytesReceived) * 8.0 / totalMs : 0;   // полезные данные в обе стороны

    logMsg("RESULT sent=" + std::to_string(sent) + " received=" + std::to_string(received) +
           " matched=" + std::to_string(matched) + " mismatched=" + std::to_string(mismatched) +
           " timeouts=" + std::to_string(timeouts) + " errors=" + std::to_string(errors));
    logMsg("RESULT total_ms=" + std::to_string(totalMs) + " rtt_avg_ms=" + std::to_string(rttAvg) +
           " rtt_min_ms=" + std::to_string(rttMin) + " rtt_max_ms=" + std::to_string(rttMax) +
           " throughput_kbps=" + std::to_string(kbps));

    // таблицы и графики
    bool newFile = !std::ifstream("results.csv").good();
    std::ofstream csv("results.csv", std::ios::app);
    if (newFile)
        csv << "id,size,count,sent,received,matched,mismatched,timeouts,errors,"
               "total_ms,rtt_avg_ms,rtt_min_ms,rtt_max_ms,bytes_sent,bytes_received,kbps\n";
    csv << id << ',' << size << ',' << count << ',' << sent << ',' << received << ','
        << matched << ',' << mismatched << ',' << timeouts << ',' << errors << ','
        << totalMs << ',' << rttAvg << ',' << rttMin << ',' << rttMax << ','
        << bytesSent << ',' << bytesReceived << ',' << kbps << '\n';

    closesocket(sock);
    WSACleanup();
    logMsg("CLIENT STOP");
    return matched == count ? 0 : 2;
}

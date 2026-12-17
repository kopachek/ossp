#pragma once
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0600
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <map>
#include <string>
#ifdef _MSC_VER
#pragma comment(lib, "ws2_32.lib")
#endif

inline std::ofstream logFile;

// Запись в консоль и в файл журнала с текущим временем
inline void logMsg(const std::string& text) {
    SYSTEMTIME t;
    GetLocalTime(&t);
    char time[32];
    std::snprintf(time, sizeof(time), "[%02d:%02d:%02d.%03d] ",
                  t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    std::cout << time << text << std::endl;
    if (logFile) logFile << time << text << std::endl;
}

// WSAGetLastError() для ошибок
inline void logWsaError(const std::string& func, int code = WSAGetLastError()) {
    char desc[256] = "unknown error";
    DWORD flags = FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS;
    DWORD english = MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US);
    if (!FormatMessageA(flags, nullptr, code, english, desc, sizeof(desc), nullptr))
        FormatMessageA(flags, nullptr, code, 0, desc, sizeof(desc), nullptr);
    std::string s = desc;
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
    logMsg("ERROR " + func + " code=" + std::to_string(code) + " (" + s + ")");
}

// Парсинг аргументов
inline std::map<std::string, std::string> parseArgs(int argc, char* argv[]) {
    std::map<std::string, std::string> args;
    for (int i = 1; i < argc; i += 2) {
        std::string key = argv[i];
        if (key.rfind("--", 0) != 0 || i + 1 >= argc)
            throw std::runtime_error("bad argument: " + key);
        args[key.substr(2)] = argv[i + 1];
    }
    return args;
}

// Числовой параметр с проверкой диапазона
inline int getInt(const std::map<std::string, std::string>& args,
                  const std::string& name, int def, int min, int max) {
    auto it = args.find(name);
    if (it == args.end()) return def;
    size_t used = 0;
    int value = 0;
    try { value = std::stoi(it->second, &used); } catch (...) { used = 0; }
    if (used == 0 || used != it->second.size() || value < min || value > max)
        throw std::runtime_error("--" + name + " must be a number from " +
                                 std::to_string(min) + " to " + std::to_string(max));
    return value;
}

inline sockaddr_in makeAddress(const std::string& host, int port) {
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<u_short>(port));
    if (inet_pton(AF_INET, host.c_str(), &addr.sin_addr) != 1)
        throw std::runtime_error("bad IP address: " + host);
    return addr;
}

inline std::string addressToString(const sockaddr_in& addr) {
    char ip[INET_ADDRSTRLEN] = "?";
    inet_ntop(AF_INET, const_cast<in_addr*>(&addr.sin_addr), ip, sizeof(ip));
    return std::string(ip) + ":" + std::to_string(ntohs(addr.sin_port));
}

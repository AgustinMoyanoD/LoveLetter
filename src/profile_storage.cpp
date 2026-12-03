#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>

#include <algorithm>
#include <cctype>
#include <random>
#include <string>

#include "profile_storage.hpp"

namespace profile_storage {

namespace {

std::wstring getAppDataFolder() {
    DWORD len = GetEnvironmentVariableW(L"APPDATA", nullptr, 0);
    if (len == 0) {
        return L".";
    }
    std::wstring buf(len, L'\0');
    DWORD written = GetEnvironmentVariableW(L"APPDATA", &buf[0], len);
    if (written == 0) {
        return L".";
    }
    buf.resize(written);
    return buf;
}

std::string generateMailboxId() {
    static constexpr char kHex[] = "0123456789ABCDEF";
    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_int_distribution<int> dist(0, 15);

    std::string id = "LL-";
    for (int i = 0; i < 8; ++i) {
        id.push_back(kHex[dist(gen)]);
    }
    return id;
}

bool readFileAscii(const std::wstring& path, std::string& outContent) {
    HANDLE hFile = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) {
        return false;
    }
    char buffer[1024]{};
    DWORD bytesRead = 0;
    const BOOL ok = ReadFile(hFile, buffer, sizeof(buffer) - 1, &bytesRead, nullptr);
    CloseHandle(hFile);
    if (!ok || bytesRead == 0) {
        return false;
    }
    outContent.assign(buffer, bytesRead);
    return true;
}

bool writeFileAscii(const std::wstring& path, const std::string& content) {
    HANDLE hFile = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) {
        return false;
    }
    DWORD bytesWritten = 0;
    const BOOL ok = WriteFile(hFile, content.data(), static_cast<DWORD>(content.size()), &bytesWritten, nullptr);
    CloseHandle(hFile);
    return ok && bytesWritten == content.size();
}

std::string trimAscii(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) {
        ++start;
    }
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) {
        --end;
    }
    return s.substr(start, end - start);
}

} // namespace

std::string loadOrCreateMailboxId() {
    const std::wstring dirPath = getAppDataFolder() + L"\\LoveLetter";
    CreateDirectoryW(dirPath.c_str(), nullptr);

    const std::wstring filePath = dirPath + L"\\profile.cfg";
    std::string content;
    if (readFileAscii(filePath, content)) {
        const std::string prefix = "mailbox_id=";
        const size_t pos = content.find(prefix);
        if (pos != std::string::npos) {
            const size_t lineEnd = content.find('\n', pos);
            std::string existing = trimAscii(content.substr(pos + prefix.size(), lineEnd - (pos + prefix.size())));
            if (!existing.empty()) {
                return existing;
            }
        }
    }

    const std::string created = generateMailboxId();
    writeFileAscii(filePath, "mailbox_id=" + created + "\n");
    return created;
}

std::string generateSessionCode() {
    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_int_distribution<int> dist(0, 25);

    std::string code(4, 'A');
    for (int i = 0; i < 4; ++i) {
        code[static_cast<size_t>(i)] = static_cast<char>('A' + dist(gen));
    }
    return code;
}

std::string loadServerUrl() {
    const std::wstring filePath = getAppDataFolder() + L"\\LoveLetter\\profile.cfg";
    std::string content;
    if (!readFileAscii(filePath, content)) {
        return {};
    }
    const std::string prefix = "server_url=";
    const size_t pos = content.find(prefix);
    if (pos == std::string::npos) {
        return {};
    }
    const size_t valStart = pos + prefix.size();
    const size_t lineEnd = content.find('\n', valStart);
    const size_t len = (lineEnd == std::string::npos) ? std::string::npos : (lineEnd - valStart);
    return trimAscii(content.substr(valStart, len));
}

} // namespace profile_storage

#include "OfflineMode.h"
#include <algorithm>
#include <cctype>
#include <cwctype>
#include <mutex>
#include <string>
#include <vector>

namespace tv::offline {
namespace {
std::mutex gBlockedMutex;
std::vector<std::string> gBlockedTargets;

bool asciiEqualsFold(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        char ca = static_cast<char>(std::tolower(static_cast<unsigned char>(a[i])));
        char cb = static_cast<char>(std::tolower(static_cast<unsigned char>(b[i])));
        if (ca != cb) return false;
    }
    return true;
}

bool wideEqualsFold(std::wstring_view a, std::wstring_view b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        wchar_t ca = static_cast<wchar_t>(std::towlower(static_cast<wint_t>(a[i])));
        wchar_t cb = static_cast<wchar_t>(std::towlower(static_cast<wint_t>(b[i])));
        if (ca != cb) return false;
    }
    return true;
}
} // namespace

bool enabled() {
    // LAN-only hardened build: outbound internet is unconditionally disabled.
    return true;
}

bool isLoopbackHost(std::string_view host) {
    if (host == "localhost" || asciiEqualsFold(host, "localhost")) return true;
    // 127.0.0.0/8
    if (host.size() >= 2 && host.size() <= 15 && host.substr(0, 4) == "127.") {
        bool digits = true;
        for (char c : host) {
            if (c == '.') continue;
            if (c < '0' || c > '9') { digits = false; break; }
        }
        if (digits) return true;
    }
    if (host == "::1" || asciiEqualsFold(host, "::1")) return true;
    return false;
}

bool isLoopbackHostW(std::wstring_view host) {
    if (wideEqualsFold(host, L"localhost")) return true;
    if (host.size() >= 2 && host.size() <= 15 && host.substr(0, 4) == L"127.") {
        bool digits = true;
        for (wchar_t c : host) {
            if (c == L'.') continue;
            if (c < L'0' || c > L'9') { digits = false; break; }
        }
        if (digits) return true;
    }
    if (wideEqualsFold(host, L"::1")) return true;
    return false;
}

void noteBlocked(std::string_view target) {
    std::lock_guard lock(gBlockedMutex);
    if (gBlockedTargets.size() < 64) {
        gBlockedTargets.emplace_back(target);
    }
}

} // namespace tv::offline

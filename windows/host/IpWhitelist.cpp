#include "IpWhitelist.h"
#include "SettingsStore.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <mutex>

namespace tv {
namespace {

// Portable decimal parse with full-consumption check.
bool parseDec(std::string_view s, uint32_t max, uint32_t& out) {
    if (s.empty()) return false;
    uint64_t v = 0;
    for (char c : s) {
        if (c < '0' || c > '9') return false;
        v = v * 10 + static_cast<uint32_t>(c - '0');
        if (v > max) return false;
    }
    out = static_cast<uint32_t>(v);
    return true;
}

bool parseDecBase16(std::string_view s, uint32_t& out);

// Parses a dotted-quad IPv4 into 4 bytes (host order).
bool parseV4(std::string_view s, uint8_t out[4]) {
    uint32_t parts[4]{};
    size_t start = 0;
    for (int i = 0; i < 4; ++i) {
        size_t dot = s.find('.', start);
        std::string_view part = s.substr(start, dot == std::string_view::npos ? std::string_view::npos : dot - start);
        if (part.empty() || !parseDec(part, 255, parts[i])) return false;
        out[i] = static_cast<uint8_t>(parts[i]);
        if (dot == std::string_view::npos) { return i == 3; }
        start = dot + 1;
    }
    return false;
}

// Parses one hextet group; if it contains '.', it is an embedded IPv4 that
// fills 2 groups (4 bytes). Returns number of 16-bit groups consumed.
bool parseV6Group(std::string_view group, uint8_t* bytes2) {
    if (group.empty() || group.size() > 39) return false;
    if (group.find('.') != std::string_view::npos) {
        uint8_t v4[4]{};
        if (!parseV4(group, v4)) return false;
        bytes2[0] = v4[0]; bytes2[1] = v4[1];
        bytes2[2] = v4[2]; bytes2[3] = v4[3];
        return 2;
    }
    uint32_t val = 0;
    if (!parseDecBase16(group, val)) return false;
    bytes2[0] = static_cast<uint8_t>(val >> 8);
    bytes2[1] = static_cast<uint8_t>(val & 0xFF);
    return 1;
}

// Parses an IPv6 literal into 16 bytes. Supports "::" compression and
// embedded IPv4 at the tail. Based on RFC 4291 textual representation.
bool parseV6(std::string_view s, uint8_t out[16]) {
    if (s.empty()) return false;
    uint8_t result[16]{};

    // Split around a single "::" (the only allowed compression).
    size_t dc = s.find("::");
    if (dc != std::string_view::npos && s.find("::", dc + 2) != std::string_view::npos) return false;

    std::string_view left = s.substr(0, dc == std::string_view::npos ? s.size() : dc);
    std::string_view right = dc == std::string_view::npos ? std::string_view{} : s.substr(dc + 2);

    // Parse a colon-separated side into a temp buffer (left-to-right).
    // Returns number of 16-bit groups, or -1 on error.
    auto collect = [&](std::string_view part, uint8_t* dest) -> int {
        if (part.empty()) return 0;
        int groups = 0;
        size_t i = 0;
        while (i < part.size()) {
            size_t j = part.find(':', i);
            std::string_view group = part.substr(i, j == std::string_view::npos ? std::string_view::npos : j - i);
            uint8_t tmp[4]{};
            int consumed = parseV6Group(group, tmp);
            if (consumed <= 0 || groups + consumed > 8) return -1;
            std::copy(tmp, tmp + consumed * 2, dest + groups * 2);
            groups += consumed;
            if (j == std::string_view::npos) break;
            i = j + 1;
            if (i == part.size()) return -1; // trailing single colon
        }
        return groups;
    };

    if (dc == std::string_view::npos) {
        uint8_t buf[16]{};
        int g = collect(left, buf);
        if (g != 8) return false;
        std::copy(buf, buf + 16, result);
    } else {
        uint8_t lbuf[16]{}, rbuf[16]{};
        int lg = collect(left, lbuf);
        int rg = collect(right, rbuf);
        if (lg < 0 || rg < 0 || lg + rg >= 8) return false; // "::" compresses >= 1 group
        std::copy(lbuf, lbuf + lg * 2, result);
        std::copy(rbuf, rbuf + rg * 2, result + (8 - rg) * 2);
    }
    std::copy(result, result + 16, out);
    return true;
}

bool parseDecBase16(std::string_view s, uint32_t& out) {
    if (s.empty() || s.size() > 4) return false;
    uint32_t v = 0;
    for (char c : s) {
        v <<= 4;
        if (c >= '0' && c <= '9') v |= static_cast<uint32_t>(c - '0');
        else if (c >= 'a' && c <= 'f') v |= static_cast<uint32_t>(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') v |= static_cast<uint32_t>(c - 'A' + 10);
        else return false;
    }
    out = v;
    return true;
}

std::string_view trim(std::string_view s) {
    auto first = s.find_first_not_of(" \t\r\n");
    if (first == std::string_view::npos) return {};
    auto last = s.find_last_not_of(" \t\r\n");
    return s.substr(first, last - first + 1);
}

bool isLoopbackV4(const uint8_t b[4]) { return b[0] == 127; }
bool isLoopbackV6(const uint8_t b[16]) {
    for (int i = 0; i < 15; ++i) if (b[i] != 0) return false;
    return b[15] == 1;
}

bool matchBytes(const uint8_t* addr, const uint8_t* net, int prefixBytes, int remBits, int totalBytes) {
    // Compare every fully-covered byte first.
    for (int i = 0; i < prefixBytes && i < totalBytes; ++i) {
        if (addr[i] != net[i]) return false;
    }
    // Then the partial byte, if any.
    if (remBits > 0 && prefixBytes < totalBytes) {
        uint8_t mask = static_cast<uint8_t>(0xFFu << (8 - remBits));
        if ((addr[prefixBytes] & mask) != (net[prefixBytes] & mask)) return false;
    }
    return true;
}

} // namespace

bool parseIpRule(std::string_view input, IpRule& out) {
    input = trim(input);
    if (input.empty()) return false;
    size_t slash = input.find('/');
    std::string_view addr = input.substr(0, slash);
    IpRule rule;

    if (addr.find(':') != std::string_view::npos) {
        uint8_t b[16]{};
        if (!parseV6(addr, b)) return false;
        rule.family = 23; // AF_INET6 on Windows
        std::copy(b, b + 16, rule.bytes);
        int maxPrefix = 128;
        if (slash != std::string_view::npos) {
            uint32_t p = 0;
            if (!parseDec(input.substr(slash + 1), maxPrefix, p) || p == 0) return false;
            rule.prefix = static_cast<int>(p);
        } else {
            rule.prefix = 128;
        }
    } else {
        uint8_t b[4]{};
        if (!parseV4(addr, b)) return false;
        rule.family = 2; // AF_INET
        std::copy(b, b + 4, rule.bytes);
        int maxPrefix = 32;
        if (slash != std::string_view::npos) {
            uint32_t p = 0;
            if (!parseDec(input.substr(slash + 1), maxPrefix, p) || p == 0) return false;
            rule.prefix = static_cast<int>(p);
        } else {
            rule.prefix = 32;
        }
        // Mask the network address.
        int full = rule.prefix / 8, rem = rule.prefix % 8;
        uint8_t mask = rem ? static_cast<uint8_t>(0xFFu << (8 - rem)) : 0;
        for (int i = 0; i < 4; ++i) {
            if (i < full) continue;
            if (i == full) rule.bytes[i] &= mask;
            else rule.bytes[i] = 0;
        }
    }

    // Canonical text: normalized address + prefix.
    char buf[64];
    if (rule.family == 2) {
        std::snprintf(buf, sizeof(buf), "%u.%u.%u.%u/%d", rule.bytes[0], rule.bytes[1], rule.bytes[2], rule.bytes[3], rule.prefix);
    } else {
        // Emit compressed-ish full form; sufficient for echo/display.
        std::snprintf(buf, sizeof(buf),
            "%02x%02x:%02x%02x:%02x%02x:%02x%02x:%02x%02x:%02x%02x:%02x%02x:%02x%02x/%d",
            rule.bytes[0], rule.bytes[1], rule.bytes[2], rule.bytes[3], rule.bytes[4], rule.bytes[5],
            rule.bytes[6], rule.bytes[7], rule.bytes[8], rule.bytes[9], rule.bytes[10], rule.bytes[11],
            rule.bytes[12], rule.bytes[13], rule.bytes[14], rule.bytes[15], rule.prefix);
    }
    rule.text = buf;
    out = std::move(rule);
    return true;
}

bool isValidIpRule(std::string_view input) {
    IpRule rule;
    return parseIpRule(input, rule);
}

bool ipMatchesRule(std::string_view address, const IpRule& rule) {
    if (rule.family == 2) {
        uint8_t b[4]{};
        if (!parseV4(trim(address), b)) return false;
        int full = rule.prefix / 8, rem = rule.prefix % 8;
        return matchBytes(b, rule.bytes, full, rem, 4);
    }
    if (rule.family == 23) {
        uint8_t b[16]{};
        if (!parseV6(trim(address), b)) return false;
        int full = rule.prefix / 8, rem = rule.prefix % 8;
        return matchBytes(b, rule.bytes, full, rem, 16);
    }
    return false;
}

IpWhitelist::Snapshot IpWhitelist::load() const {
    Snapshot snap;
    auto doc = settings::read();
    auto obj = doc["ipWhitelist"];
    if (!obj.isObject()) return snap;
    snap.enabled = obj.boolean("enabled", false);
    obj["rules"].forEachArray([&](JsonVal item) {
        if (!item.isString()) return;
        IpRule rule;
        if (parseIpRule(item.str(), rule)) snap.rules.push_back(std::move(rule));
    });
    return snap;
}

bool IpWhitelist::save(bool enabled, const std::vector<std::string>& rules, std::string* err) {
    std::vector<IpRule> parsed;
    parsed.reserve(rules.size());
    for (const auto& r : rules) {
        IpRule rule;
        if (!parseIpRule(r, rule)) {
            if (err) *err = "Invalid IP or CIDR: " + r;
            return false;
        }
        parsed.push_back(std::move(rule));
    }

    bool ok = settings::update([&](MutJsonVal root) {
        auto obj = root.ensureObj("ipWhitelist");
        obj.set("enabled", enabled);
        auto arr = obj.addArr("rules");
        for (const auto& r : rules) arr.push(r);
    }, err);
    if (!ok) return false;

    std::unique_lock lock(mutex_);
    cached_.enabled = enabled;
    cached_.rules = std::move(parsed);
    cachedReady_ = true;
    return true;
}

bool IpWhitelist::isAllowed(const Snapshot& snap, std::string_view peerIp) {
    peerIp = trim(peerIp);
    // Local management must always work; these never traverse the LAN listener.
    uint8_t v4[4]{};
    if (parseV4(peerIp, v4) && isLoopbackV4(v4)) return true;
    uint8_t v6[16]{};
    if (parseV6(peerIp, v6) && isLoopbackV6(v6)) return true;

    if (!snap.enabled) return true; // allow-list disabled => no restriction (LAN mode default)
    for (const auto& rule : snap.rules) {
        if (ipMatchesRule(peerIp, rule)) return true;
    }
    return false; // enabled but not matched => deny
}

bool IpWhitelist::permits(std::string_view peerIp) const {
    return isAllowed(load(), peerIp);
}

void IpWhitelist::refresh() {
    auto snap = load();
    std::unique_lock lock(mutex_);
    cached_ = std::move(snap);
    cachedReady_ = true;
}

bool IpWhitelist::cachedPermits(std::string_view peerIp) const {
    std::shared_lock lock(mutex_);
    if (!cachedReady_) {
        lock.unlock();
        const_cast<IpWhitelist*>(this)->refresh();
        std::shared_lock again(mutex_);
        return isAllowed(cached_, peerIp);
    }
    return isAllowed(cached_, peerIp);
}

IpWhitelist& globalIpWhitelist() {
    static IpWhitelist instance;
    return instance;
}

} // namespace tv

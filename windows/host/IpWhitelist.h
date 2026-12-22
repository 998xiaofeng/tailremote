#pragma once
#include <cstdint>
#include <shared_mutex>
#include <string>
#include <string_view>
#include <vector>

namespace tv {

// One normalized allow-list rule. A rule is either an exact IPv4/IPv6 host
// (prefix length 32 / 128) or a CIDR network (address masked with prefix).
struct IpRule {
    int family = 0;          // AF_INET (2) or AF_INET6 (23) on Windows; 0 = invalid
    uint8_t bytes[16]{};     // network address, host order, left-aligned (v4 uses first 4)
    int prefix = -1;         // prefix length
    std::string text;        // canonical rule text for UI echo
};

// Pure helpers (no locking) — also used by unit tests.
// Parses "192.168.1.10", "192.168.1.0/24", "fd00::1", "fd00::/64".
bool parseIpRule(std::string_view input, IpRule& out);
// Returns true when `address` is covered by `rule`.
bool ipMatchesRule(std::string_view address, const IpRule& rule);
// Validates a human-entered rule string (trims whitespace).
bool isValidIpRule(std::string_view input);

// Thread-safe, process-wide allow-list used by both the HTTP layer and the
// WebRTC/ICE layer. A snapshot is captured once per request / per UDP packet.
class IpWhitelist {
public:
    struct Snapshot {
        bool enabled = false;
        std::vector<IpRule> rules;
    };

    // Loads rules from settings.json (`ipWhitelist` object). Safe to call often.
    Snapshot load() const;

    // Atomically replaces the persisted allow-list. Returns false on invalid input
    // (any invalid rule rejects the whole update) or a settings write failure.
    bool save(bool enabled, const std::vector<std::string>& rules, std::string* err = nullptr);

    // True when `peerIp` is allowed under `snap`.
    // Loopback (127.0.0.0/8, ::1) is always allowed for local management.
    static bool isAllowed(const Snapshot& snap, std::string_view peerIp);

    // Convenience: load + isAllowed.
    bool permits(std::string_view peerIp) const;

    // Re-reads settings into an in-memory cache used by the hot UDP path.
    void refresh();
    bool cachedPermits(std::string_view peerIp) const;

private:
    mutable std::shared_mutex mutex_;
    Snapshot cached_;
    bool cachedReady_ = false;
};

IpWhitelist& globalIpWhitelist();

} // namespace tv

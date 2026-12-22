#pragma once
#include <atomic>
#include <string_view>

namespace tv::offline {

// This build is "LAN-only / fully offline": the host must never originate a
// connection to the public internet. Everything that needs a network peer is
// restricted to the local machine (127.0.0.1 / ::1).
//
// `enabled()` is true for this build. It is kept as a function (rather than a
// hard #define) so the guard is centralized and easy to audit/test.
bool enabled();

// Hosts that are always permitted as an outbound target (local management
// API, panel<->host loopback). Comparison is exact and case-insensitive.
bool isLoopbackHost(std::string_view host);
bool isLoopbackHostW(std::wstring_view host);

// Auditing hook: records a blocked outbound attempt (no network I/O happens).
// Safe to call from any thread; bounded internally.
void noteBlocked(std::string_view target);

} // namespace tv::offline

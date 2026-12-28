#include "resolver.h"

#include <cstring>

#include "engine_events.h"
#include "lwip/dns.h"
#include "lwip/tcpip.h"

namespace rrc {
namespace {

uint32_t ipv4_of(const ip_addr_t *address) {
    return address != nullptr && IP_IS_V4(address) ? ip4_addr_get_u32(ip_2_ip4(address)) : 0;
}

}  // namespace

void Resolver::resolve(const char *host) {
    if (busy_.exchange(true)) {
        return;
    }
    std::strncpy(host_.data(), host, host_.size() - 1);
    // Never blocks: a full mailbox of the TCP/IP task counts as a failed lookup, which is asked again
    if (tcpip_try_callback(lookup, this) != ERR_OK) {
        finish(0);
    }
}

void Resolver::lookup(void *context) {
    Resolver &resolver = *static_cast<Resolver *>(context);
    const auto found = [](const char *, const ip_addr_t *address, void *argument) {
        static_cast<Resolver *>(argument)->finish(ipv4_of(address));
    };
    ip_addr_t address = {};
    const err_t result = dns_gethostbyname_addrtype(resolver.host_.data(), &address, found, &resolver,
                                                    LWIP_DNS_ADDRTYPE_IPV4);
    if (result != ERR_INPROGRESS) {
        resolver.finish(result == ERR_OK ? ipv4_of(&address) : 0);  // A dotted address or a cached name
    }
}

void Resolver::finish(uint32_t address) {
    address_.store(address, std::memory_order_relaxed);
    ready_.store(true, std::memory_order_release);
    notify_engine(engine_, engine_event::kResolved);
}

std::optional<Resolver::Answer> Resolver::take() {
    if (!ready_.exchange(false, std::memory_order_acquire)) {
        return std::nullopt;
    }
    const uint32_t address = address_.load(std::memory_order_relaxed);
    Answer answer;
    answer.host = host_;
    busy_.store(false);
    answer.found = address != 0;
    std::memcpy(answer.address.data(), &address, answer.address.size());  // Network order is a.b.c.d
    return answer;
}

}  // namespace rrc

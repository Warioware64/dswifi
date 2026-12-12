// SPDX-License-Identifier: MIT
//
// Copyright (C) 2026 The Half-Life DS port's authors

// A name looked up without waiting (dswifi_lwip.h): lwIP's own DNS, asked
// under the core lock, its answer kept for the caller to poll. getaddrinfo()
// waits for the answer, up to some seconds a server when none comes, and the
// calling thread does nothing else meanwhile.

#ifdef DSWIFI_ENABLE_LWIP

#include <stdint.h>

#include <nds.h>
#include <dswifi_lwip.h>

#include "arm9/lwip/lwip_nds.h"
#include "arm9/lwip/sys.h"

#include "lwip/dns.h"
#include "lwip/ip_addr.h"

typedef enum
{
    RESOLVE_IDLE,
    RESOLVE_WAITING,
    RESOLVE_FOUND,
    RESOLVE_FAILED,
} resolve_state_t;

// One lookup at a time. Each has a number: an answer that comes for one that
// was cancelled or replaced (lwIP can't take a question back) is dropped.
// The answer comes in lwIP's thread and is read in the caller's; the threads
// are cooperative, so neither sees the other half-way.
static resolve_state_t resolve_state = RESOLVE_IDLE;
static uint32_t resolve_number;
static uint32_t resolve_ipv4;

static void resolve_found(const char *name, const ip_addr_t *addr, void *arg)
{
    (void)name;

    if ((uint32_t)(uintptr_t)arg != resolve_number || resolve_state != RESOLVE_WAITING)
        return;

    if (addr != NULL && IP_IS_V4(addr))
    {
        resolve_ipv4 = ip4_addr_get_u32(ip_2_ip4(addr));
        resolve_state = RESOLVE_FOUND;
    }
    else
    {
        resolve_state = RESOLVE_FAILED;
    }
}

int Wifi_LwipResolvePoll(uint32_t *ipv4)
{
    switch (resolve_state)
    {
        case RESOLVE_FOUND:
            if (ipv4 != NULL)
                *ipv4 = resolve_ipv4;
            return 1;
        case RESOLVE_WAITING:
            return 0;
        default:
            return -1;
    }
}

int Wifi_LwipResolveBegin(const char *name)
{
    resolve_number++;
    resolve_state = RESOLVE_FAILED;

    if (!wifi_lwip_enabled || name == NULL)
        return -1;

    resolve_state = RESOLVE_WAITING;

    ip_addr_t addr;

    sys_lock_tcpip_core();
    err_t err = dns_gethostbyname_addrtype(name, &addr, resolve_found,
                                           (void *)(uintptr_t)resolve_number,
                                           LWIP_DNS_ADDRTYPE_IPV4);
    sys_unlock_tcpip_core();

    // Known at once: an address written as numbers, or a name asked before.
    if (err == ERR_OK)
    {
        resolve_state = RESOLVE_WAITING;
        resolve_found(name, &addr, (void *)(uintptr_t)resolve_number);
    }
    else if (err != ERR_INPROGRESS)
    {
        resolve_state = RESOLVE_FAILED;
    }

    return Wifi_LwipResolvePoll(NULL);
}

void Wifi_LwipResolveCancel(void)
{
    resolve_number++;
    resolve_state = RESOLVE_IDLE;
}

#endif // DSWIFI_ENABLE_LWIP

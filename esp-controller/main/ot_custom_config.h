#pragma once

// ESP-IDF enables the SRP and DNS-SD servers only together with its Border Router mode,
// which needs Wi-Fi or Ethernet. Standalone mode needs just the two servers on Thread.
// Included by ESP-IDF's OpenThread config through CONFIG_OPENTHREAD_HEADER_CUSTOM.
#define OPENTHREAD_CONFIG_SRP_SERVER_ENABLE 1
#define OPENTHREAD_CONFIG_DNSSD_SERVER_ENABLE 1

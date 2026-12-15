#ifndef STORAGE_COAP_H_
#define STORAGE_COAP_H_

#include <stdbool.h>
#include <stdint.h>

#include <openthread/ip6.h>

#define SUB_URI_LEN 15

struct subscriber_info {
    char addr[OT_IP6_ADDRESS_STRING_SIZE];
    uint16_t port;
    char uri[SUB_URI_LEN + 1];
    uint32_t age_s;
    uint8_t fails;
};

struct push_stats {
    uint32_t sent;
    uint32_t acked;
    uint32_t failed;
};

// Starts the CoAP server with /hb and /sub. Call once at boot.
void storage_coap_start(void);

// The functions below take the OpenThread mutex themselves: do not call them from the OpenThread thread.
void storage_coap_set_push_con(bool con);
bool storage_coap_push_con(void);
uint32_t storage_coap_subscriber_count(void);
// Copies subscriber n (0-based, only live ones). Returns false past the end.
bool storage_coap_get_subscriber(uint32_t n, struct subscriber_info* out);
void storage_coap_get_push_stats(struct push_stats* stats);
void storage_coap_clear_stats(void);

#endif  // STORAGE_COAP_H_

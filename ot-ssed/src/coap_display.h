#ifndef COAP_DISPLAY_H_
#define COAP_DISPLAY_H_

#include <stdbool.h>
#include <stdint.h>

#include <openthread/ip6.h>

#include "update.h"

struct coap_display_status {
    char target[OT_IP6_ADDRESS_STRING_SIZE];  // empty if not set
    const char* subscription;
    uint32_t received;
    uint32_t missed;
    uint32_t senders;
    bool has_last;
    struct update last;
};

void coap_display_init(void);
void coap_display_start(void);
void coap_display_stop(void);
void coap_display_subscribe_now(void);
int coap_display_set_target(const char* addr);
void coap_display_get_status(struct coap_display_status* status);

#endif  // COAP_DISPLAY_H_

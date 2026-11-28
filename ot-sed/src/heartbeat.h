#ifndef HEARTBEAT_H_
#define HEARTBEAT_H_

#include <stdbool.h>
#include <stdint.h>

#include <openthread/ip6.h>

struct heartbeat_status {
    bool running;
    bool confirmable;
    uint32_t period_s;
    uint32_t boot;
    uint32_t seq;
    char target[OT_IP6_ADDRESS_STRING_SIZE];
    char last_result[48];
};

void heartbeat_init(void);
void heartbeat_start(void);
void heartbeat_stop(void);
void heartbeat_send_now(void);
int heartbeat_set_target(const char* addr);
void heartbeat_set_period(uint32_t seconds);
void heartbeat_set_confirmable(bool confirmable);
void heartbeat_set_boot(uint32_t boot);
void heartbeat_get_status(struct heartbeat_status* status);

#endif  // HEARTBEAT_H_

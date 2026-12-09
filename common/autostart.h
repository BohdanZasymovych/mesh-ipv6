#ifndef AUTOSTART_H_
#define AUTOSTART_H_

#include <openthread/error.h>
#include <openthread/instance.h>

// Prepares the instance before Thread starts (e.g. link mode and periods). Called with the OpenThread mutex held.
typedef otError (*thread_setup_t)(otInstance* instance);

// Stores the dataset built into the firmware (CONFIG_MESH_DATASET_HEX, if set and different from the stored one),
// runs setup (may be NULL), then starts Thread if a network (active dataset) is stored in flash.
// Needs CONFIG_OPENTHREAD_MANUAL_START: without a dataset nothing is started and no default network appears.
void thread_autostart(thread_setup_t setup);

#endif  // AUTOSTART_H_

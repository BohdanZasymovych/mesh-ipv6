#pragma once

// ESP counterpart of common/autostart.c for the nRF boards: stores the dataset built into the firmware
// (MESH_DATASET_HEX from thread.dataset, if set and a different network is stored), then starts Thread
// as a router that children avoid (low parent priority) and enables the SRP server the plug registers on.
// Call after esp_matter::start(), which creates the OpenThread instance.
void thread_autostart();

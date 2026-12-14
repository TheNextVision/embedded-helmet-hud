#pragma once
struct esp_partition_t{int id;};
extern bool hasSlot;
extern esp_partition_t testRunning,testNext;
inline const esp_partition_t* esp_ota_get_next_update_partition(void*){return hasSlot?&testNext:nullptr;}
inline const esp_partition_t* esp_ota_get_running_partition(){return &testRunning;}

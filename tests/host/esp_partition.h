#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
struct esp_partition_t{uint32_t address,size;};
constexpr int ESP_PARTITION_TYPE_DATA=1,ESP_PARTITION_SUBTYPE_DATA_SPIFFS=0x82,ESP_OK=0;
extern esp_partition_t mockPartition;extern bool mockPartitionPresent,mockPartitionBlank,mockPartitionReadOK;
inline const esp_partition_t* esp_partition_find_first(int,int,const char*){return mockPartitionPresent?&mockPartition:nullptr;}
inline int esp_partition_read(const esp_partition_t* p,size_t off,void* dst,size_t n){if(!mockPartitionReadOK||off+n>p->size)return -1;memset(dst,mockPartitionBlank?255:0,n);return ESP_OK;}

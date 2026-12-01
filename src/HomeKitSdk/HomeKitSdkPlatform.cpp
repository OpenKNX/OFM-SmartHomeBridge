#if !defined(SMARTHOMEBRIDGE_DEVICESONLY) && !defined(OPENBUS_MATTER)

// Platform functions of the Espressif HomeKit SDK which are replaced for OpenBUS
// (the SDK sources esp_hap_mdns.c and hap_platform_memory.c are not compiled, see scripts/esp_homekit_sdk.py).

#include <Arduino.h>
#include <mdns.h>
#include <esp_heap_caps.h>
#include <string.h>
#include "../MemoryAllocator.h"

// ---- Memory -------------------------------------------------------------------------------------------------------
// Allocations of the SDK use PSRAM when the board has it. The SDK frees some strdup() strings with
// hap_platform_memory_free() and the other way round, free() of ESP-IDF releases internal RAM and PSRAM.

extern "C" void* hap_platform_memory_malloc(size_t size)
{
    void* ptr = HS_MALLOC(size);
#if defined(BOARD_HAS_PSRAM)
    if (ptr == nullptr)
        ptr = malloc(size);
#endif
    return ptr;
}

extern "C" void* hap_platform_memory_calloc(size_t count, size_t size)
{
    void* ptr = HS_CALLOC(count, size);
#if defined(BOARD_HAS_PSRAM)
    if (ptr == nullptr)
        ptr = calloc(count, size);
#endif
    return ptr;
}

extern "C" void hap_platform_memory_free(void* ptr)
{
    free(ptr);
}

// ---- mDNS ---------------------------------------------------------------------------------------------------------
// The original implementation calls mdns_init() and sets the host name "MyHost". The OpenBUS network module owns
// mDNS (host name, _openbus service): it is used when it runs, only without it mDNS is started here.

typedef struct
{
    char type[32];
    char proto[32];
} hap_mdns_handle_t; // same layout as esp_hap_mdns.h

static bool ownMdns = false;

extern "C" int hap_mdns_serv_start(hap_mdns_handle_t* handle, const char* name, const char* type,
                                   const char* protocol, int port, mdns_txt_item_t* txt_records, size_t num_txt)
{
    strncpy(handle->type, type, sizeof(handle->type) - 1);
    handle->type[sizeof(handle->type) - 1] = 0;
    strncpy(handle->proto, protocol, sizeof(handle->proto) - 1);
    handle->proto[sizeof(handle->proto) - 1] = 0;
    // a service left over (e.g. after a de-announce that failed) would block the add
    mdns_service_remove(type, protocol);
    if (mdns_service_add(name, type, protocol, port, txt_records, num_txt) != ESP_OK)
        return -1;
    return 0;
}

extern "C" int hap_mdns_serv_update_txt(hap_mdns_handle_t* handle, mdns_txt_item_t* txt_records, size_t num_txt)
{
    return mdns_service_txt_set(handle->type, handle->proto, txt_records, num_txt) == ESP_OK ? 0 : -1;
}

extern "C" int hap_mdns_serv_name_change(hap_mdns_handle_t* handle, const char* instance_name)
{
    return mdns_service_instance_name_set(handle->type, handle->proto, instance_name) == ESP_OK ? 0 : -1;
}

extern "C" int hap_mdns_serv_stop(hap_mdns_handle_t* handle)
{
    return mdns_service_remove(handle->type, handle->proto) == ESP_OK ? 0 : -1;
}

extern "C" int hap_mdns_init()
{
    esp_err_t err = mdns_init();
    if (err == ESP_OK)
    {
        // mDNS of the network module is disabled: own host name
        ownMdns = true;
        char hostName[32];
        snprintf(hostName, sizeof(hostName), "SmartHomeBridge-%06lX", (unsigned long)(ESP.getEfuseMac() & 0xFFFFFF));
        mdns_hostname_set(hostName);
        return 0;
    }
    // ESP_ERR_INVALID_STATE: already started by the network module
    return err == ESP_ERR_INVALID_STATE ? 0 : -1;
}

extern "C" int hap_mdns_deinit()
{
    if (ownMdns)
    {
        mdns_free();
        ownMdns = false;
    }
    return 0;
}

#endif

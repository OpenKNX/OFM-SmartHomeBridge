#if !defined(SMARTHOMEBRIDGE_DEVICESONLY) && !defined(OPENBUS_MATTER)

#include "HomeKitPairing.h"
#include "OpenBUS.h"
#include <hap.h>
#include <nvs.h>
#include <esp_http_server.h>
#include <mbedtls/base64.h>
#include <mbedtls/sha256.h>
#include "../MemoryAllocator.h"

// Internal functions of the SDK (no public header)
extern "C"
{
    extern httpd_handle_t* int_handle; // HAP httpd handle, hap_platform_httpd.c
    void hap_close_all_sessions(void);
    void hap_erase_controller_info(void);
    int hap_controllers_init(void);
    int hap_mdns_announce(bool first);
}

namespace HomeKit
{
    namespace Pairing
    {
        // HomeSpan
        static const char* HomeSpanNamespace = "HAP";
        static const char* HomeSpanAccessoryKey = "ACCESSORY";
        static const char* HomeSpanControllersKey = "CONTROLLERS";
        static const char* HomeSpanConfigKey = "HAPHASH";

        struct __attribute__((packed)) HomeSpanConfig
        {
            int32_t configNumber;
            uint8_t hashCode[48];
        };

        // Espressif HomeKit SDK (esp_hap_database.c / esp_hap_controllers.c), all values are blobs
        static const char* SdkMainNamespace = "hap_main";
        static const char* SdkControllerNamespace = "hap_ctrl";
        static const char* SdkAccessoryIdKey = "acc_id";
        static const char* SdkSecretKeyKey = "ltska";
        static const char* SdkPublicKeyKey = "ltpka";
        static const char* SdkConfigNumberKey = "config_num";

        struct __attribute__((packed)) SdkController
        {
            char id[64];
            uint8_t ltpk[32];
            uint8_t perms; // 1 = admin
        };

        // Marker: migration done (an own namespace, a pairing reset of the SDK deletes "hap_main")
        static const char* MarkerNamespace = "obhk";
        static const char* MarkerKey = "hs_migrated";
        static const char* DatabaseHashKey = "db_hash";

        static bool readBlob(const char* ns, const char* key, void* data, size_t size)
        {
            nvs_handle_t handle;
            if (nvs_open(ns, NVS_READONLY, &handle) != ESP_OK)
                return false;
            size_t length = size;
            esp_err_t err = nvs_get_blob(handle, key, data, &length);
            nvs_close(handle);
            return err == ESP_OK && length == size;
        }

        static size_t blobSize(const char* ns, const char* key)
        {
            nvs_handle_t handle;
            if (nvs_open(ns, NVS_READONLY, &handle) != ESP_OK)
                return 0;
            size_t length = 0;
            if (nvs_get_blob(handle, key, nullptr, &length) != ESP_OK)
                length = 0;
            nvs_close(handle);
            return length;
        }

        static bool parseAccessoryId(const uint8_t* text, uint8_t* id)
        {
            char buffer[18];
            memcpy(buffer, text, 17);
            buffer[17] = 0;
            unsigned int v[6];
            if (sscanf(buffer, "%2X:%2X:%2X:%2X:%2X:%2X", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]) != 6)
                return false;
            for (int i = 0; i < 6; i++)
                id[i] = (uint8_t)v[i];
            return true;
        }

        static bool isMigrated()
        {
            nvs_handle_t handle;
            if (nvs_open(MarkerNamespace, NVS_READONLY, &handle) != ESP_OK)
                return false;
            uint8_t value = 0;
            bool result = nvs_get_u8(handle, MarkerKey, &value) == ESP_OK && value != 0;
            nvs_close(handle);
            return result;
        }

        static void setMigrated()
        {
            nvs_handle_t handle;
            if (nvs_open(MarkerNamespace, NVS_READWRITE, &handle) != ESP_OK)
                return;
            nvs_set_u8(handle, MarkerKey, 1);
            nvs_commit(handle);
            nvs_close(handle);
        }

        // Writes the accessory identity and the controllers into the SDK keystore
        static bool writeSdkData(const HomeSpanAccessory& accessory, const HomeSpanController* controllers, uint8_t count, int32_t configNumber)
        {
            uint8_t id[6];
            if (!parseAccessoryId(accessory.id, id))
            {
                logError("HomeKit", "Invalid accessory id");
                return false;
            }

            nvs_handle_t handle;
            if (nvs_open(SdkMainNamespace, NVS_READWRITE, &handle) != ESP_OK)
                return false;
            esp_err_t err = nvs_set_blob(handle, SdkAccessoryIdKey, id, sizeof(id));
            // The SDK keeps the 32 byte seed and the public key, libsodium uses both together as secret key
            err |= nvs_set_blob(handle, SdkSecretKeyKey, accessory.ltsk, 32);
            err |= nvs_set_blob(handle, SdkPublicKeyKey, accessory.ltpk, 32);
            if (configNumber > 0)
            {
                uint32_t number = (uint32_t)configNumber;
                err |= nvs_set_blob(handle, SdkConfigNumberKey, &number, sizeof(number));
            }
            nvs_commit(handle);
            nvs_close(handle);
            if (err != ESP_OK)
                return false;

            if (nvs_open(SdkControllerNamespace, NVS_READWRITE, &handle) != ESP_OK)
                return false;
            nvs_erase_all(handle);
            uint8_t index = 0;
            for (uint8_t i = 0; i < count && index < MaxControllers; i++)
            {
                if (!controllers[i].allocated)
                    continue;
                SdkController controller = {};
                memcpy(controller.id, controllers[i].id, sizeof(controllers[i].id));
                memcpy(controller.ltpk, controllers[i].ltpk, sizeof(controller.ltpk));
                controller.perms = controllers[i].admin ? 1 : 0;
                char key[4];
                snprintf(key, sizeof(key), "%d", index++);
                err |= nvs_set_blob(handle, key, &controller, sizeof(controller));
            }
            nvs_commit(handle);
            nvs_close(handle);
            return err == ESP_OK;
        }

        void migrateFromHomeSpan()
        {
            if (isMigrated())
                return;

            // SDK has an identity already: nothing to take over
            if (blobSize(SdkMainNamespace, SdkAccessoryIdKey) != 0)
            {
                setMigrated();
                return;
            }

            HomeSpanAccessory accessory;
            if (!readBlob(HomeSpanNamespace, HomeSpanAccessoryKey, &accessory, sizeof(accessory)))
            {
                logInfo("HomeKit", "No HomeSpan pairing data found");
                setMigrated();
                return;
            }

            if (memcmp(accessory.ltsk + 32, accessory.ltpk, 32) != 0)
                logError("HomeKit", "HomeSpan keys inconsistent, migration continues with the stored public key");

            HomeSpanController* controllers = nullptr;
            uint8_t count = 0;
            size_t size = blobSize(HomeSpanNamespace, HomeSpanControllersKey);
            if (size >= sizeof(HomeSpanController))
            {
                count = size / sizeof(HomeSpanController);
                if (count > MaxControllers)
                    count = MaxControllers;
                controllers = (HomeSpanController*)HS_CALLOC(size / sizeof(HomeSpanController), sizeof(HomeSpanController));
                if (controllers == nullptr || !readBlob(HomeSpanNamespace, HomeSpanControllersKey, controllers, (size / sizeof(HomeSpanController)) * sizeof(HomeSpanController)))
                    count = 0;
            }

            // The database differs from HomeSpan (more characteristics in the AccessoryInformation),
            // a new configuration number lets the controllers read it again
            int32_t configNumber = 0;
            HomeSpanConfig config;
            if (readBlob(HomeSpanNamespace, HomeSpanConfigKey, &config, sizeof(config)))
            {
                configNumber = config.configNumber + 1;
                if (configNumber < 1 || configNumber > 65535)
                    configNumber = 1;
            }

            uint8_t paired = 0;
            for (uint8_t i = 0; i < count; i++)
                if (controllers[i].allocated)
                    paired++;

            if (writeSdkData(accessory, controllers, count, configNumber))
            {
                setMigrated();
                logInfo("HomeKit", "HomeSpan pairing taken over: accessory id %.17s, %d controller(s), configuration number %d", (const char*)accessory.id, paired, configNumber);
            }
            else
                logError("HomeKit", "HomeSpan pairing could not be taken over");

            if (controllers != nullptr)
                free(controllers);
        }

        static bool readSdkAccessory(HomeSpanAccessory& accessory)
        {
            uint8_t id[6];
            if (!readBlob(SdkMainNamespace, SdkAccessoryIdKey, id, sizeof(id)) ||
                !readBlob(SdkMainNamespace, SdkSecretKeyKey, accessory.ltsk, 32) ||
                !readBlob(SdkMainNamespace, SdkPublicKeyKey, accessory.ltpk, 32))
                return false;
            memcpy(accessory.ltsk + 32, accessory.ltpk, 32);
            char text[18];
            snprintf(text, sizeof(text), "%02X:%02X:%02X:%02X:%02X:%02X", id[0], id[1], id[2], id[3], id[4], id[5]);
            memcpy(accessory.id, text, 17);
            return true;
        }

        static bool readSdkController(uint8_t index, HomeSpanController& controller)
        {
            char key[4];
            snprintf(key, sizeof(key), "%d", index);
            SdkController data;
            if (!readBlob(SdkControllerNamespace, key, &data, sizeof(data)))
                return false;
            memset(&controller, 0, sizeof(controller));
            controller.allocated = 1;
            controller.admin = (data.perms & 1) ? 1 : 0;
            memcpy(controller.id, data.id, sizeof(controller.id));
            memcpy(controller.ltpk, data.ltpk, sizeof(controller.ltpk));
            return true;
        }

        static std::string encode(const void* data, size_t size)
        {
            char buffer[200];
            size_t length = 0;
            if (mbedtls_base64_encode((unsigned char*)buffer, sizeof(buffer), &length, (const unsigned char*)data, size) != 0)
                return std::string();
            return std::string(buffer, length);
        }

        static bool decode(const char* base64, void* data, size_t size)
        {
            uint8_t buffer[160];
            size_t length = 0;
            if (mbedtls_base64_decode(buffer, sizeof(buffer), &length, (const unsigned char*)base64, strlen(base64)) != 0)
                return false;
            if (length != size)
                return false;
            memcpy(data, buffer, size);
            return true;
        }

        bool decodeAccessory(const char* base64, HomeSpanAccessory& accessory)
        {
            uint8_t id[6];
            return decode(base64, &accessory, sizeof(accessory)) && parseAccessoryId(accessory.id, id);
        }

        bool decodeController(const char* base64, HomeSpanController& controller)
        {
            return decode(base64, &controller, sizeof(controller));
        }

        void printInfo()
        {
            HomeSpanAccessory accessory;
            if (!readSdkAccessory(accessory))
            {
                logInfo("HomeKit", "No accessory data");
                return;
            }
            uint32_t configNumber = 0;
            readBlob(SdkMainNamespace, SdkConfigNumberKey, &configNumber, sizeof(configNumber));
            logInfo("HomeKit", "Accessory id: %.17s, configuration number: %u, SDK %s", (const char*)accessory.id, (unsigned)configNumber, hap_get_version());
            uint8_t count = 0;
            for (uint8_t i = 0; i < MaxControllers; i++)
            {
                HomeSpanController controller;
                if (!readSdkController(i, controller))
                    continue;
                count++;
                logInfo("HomeKit", "Paired controller: %.36s %s", (const char*)controller.id, controller.admin ? "(admin)" : "(regular)");
            }
            if (count == 0)
                logInfo("HomeKit", "No paired controllers");
        }

        void printExport()
        {
            HomeSpanAccessory accessory;
            if (!readSdkAccessory(accessory))
            {
                logInfo("HomeKit", "No accessory data");
                return;
            }
            std::string accessoryData = encode(&accessory, sizeof(accessory));
            openbus.logger.log("");
            openbus.logger.log("*** Pairing Data used for Cloning another Device");
            openbus.logger.log("");
            openbus.logger.log(std::string("Accessory data:  ") + accessoryData);

            for (uint8_t i = 0; i < MaxControllers; i++)
            {
                HomeSpanController controller;
                if (readSdkController(i, controller))
                    openbus.logger.log(std::string("Controller data: ") + encode(&controller, sizeof(controller)));
            }
            openbus.logger.log("");
            openbus.logger.log("*** End Pairing Data");
            openbus.logger.log("");
            // console lines are limited to 100 characters: the accessory data is imported in two parts
            openbus.logger.log("Import on the other device (OpenBUS console, one line after the other):");
            openbus.logger.log("hka " + accessoryData.substr(0, AccessoryDataLength / 2));
            openbus.logger.log("hka " + accessoryData.substr(AccessoryDataLength / 2));
            for (uint8_t i = 0; i < MaxControllers; i++)
            {
                HomeSpanController controller;
                if (readSdkController(i, controller))
                    openbus.logger.log("hkc " + encode(&controller, sizeof(controller)));
            }
            openbus.logger.log("hk save");
            openbus.logger.log("");
        }

        bool saveClone(const HomeSpanAccessory& accessory, const HomeSpanController* controllers, uint8_t count)
        {
            // configuration number: increment the current one, controllers that knew this id read the database again
            int32_t configNumber = 0;
            uint32_t current = 0;
            if (readBlob(SdkMainNamespace, SdkConfigNumberKey, &current, sizeof(current)))
                configNumber = current >= 65535 ? 1 : current + 1;
            bool result = writeSdkData(accessory, controllers, count, configNumber);
            if (result)
                setMigrated();
            return result;
        }

        static void hashUpdate(mbedtls_sha256_context* ctx, const void* data, size_t size)
        {
            mbedtls_sha256_update(ctx, (const unsigned char*)data, size);
        }

        static void hashString(mbedtls_sha256_context* ctx, const char* text)
        {
            if (text != nullptr)
                hashUpdate(ctx, text, strlen(text) + 1);
        }

        void updateConfigNumberOnDatabaseChange()
        {
            // Structure of the database like the HomeSpan hash: ids, types, permissions, formats (no values)
            uint8_t hash[32];
            mbedtls_sha256_context ctx;
            mbedtls_sha256_init(&ctx);
            mbedtls_sha256_starts(&ctx, 0);
            for (hap_acc_t* ha = hap_get_first_acc(); ha != nullptr; ha = hap_acc_get_next(ha))
            {
                uint32_t aid = hap_acc_get_aid(ha);
                hashUpdate(&ctx, &aid, sizeof(aid));
                for (hap_serv_t* hs = hap_acc_get_first_serv(ha); hs != nullptr; hs = hap_serv_get_next(hs))
                {
                    uint32_t iid = hap_serv_get_iid(hs);
                    hashUpdate(&ctx, &iid, sizeof(iid));
                    hashString(&ctx, hap_serv_get_type_uuid(hs));
                    for (hap_char_t* hc = hap_serv_get_first_char(hs); hc != nullptr; hc = hap_char_get_next(hc))
                    {
                        uint32_t values[3] = {hap_char_get_iid(hc), hap_char_get_perm(hc), (uint32_t)hap_char_get_format(hc)};
                        hashUpdate(&ctx, values, sizeof(values));
                        hashString(&ctx, hap_char_get_type_uuid(hc));
                    }
                }
            }
            mbedtls_sha256_finish(&ctx, hash);
            mbedtls_sha256_free(&ctx);

            uint8_t stored[32];
            if (readBlob(MarkerNamespace, DatabaseHashKey, stored, sizeof(stored)) && memcmp(stored, hash, sizeof(hash)) == 0)
                return;

            nvs_handle_t handle;
            if (nvs_open(MarkerNamespace, NVS_READWRITE, &handle) == ESP_OK)
            {
                nvs_set_blob(handle, DatabaseHashKey, hash, sizeof(hash));
                nvs_commit(handle);
                nvs_close(handle);
            }
            logInfo("HomeKit", "Accessory database changed, configuration number is incremented");
            hap_update_config_number();
        }

        static void unpairInHapTask(void*)
        {
            hap_close_all_sessions();
            hap_erase_controller_info();
            hap_controllers_init(); // reloads the (now empty) list and opens the pairing mode
            hap_mdns_announce(false);
            logInfo("HomeKit", "All controller pairings deleted, the device can be paired again");
        }

        void unpairAll()
        {
            if (int_handle != nullptr && httpd_queue_work(*int_handle, unpairInHapTask, nullptr) == ESP_OK)
                return;
            // HAP not running: delete only the stored data
            nvs_handle_t handle;
            if (nvs_open(SdkControllerNamespace, NVS_READWRITE, &handle) == ESP_OK)
            {
                nvs_erase_all(handle);
                nvs_commit(handle);
                nvs_close(handle);
            }
            logInfo("HomeKit", "All controller pairings deleted");
        }

        void resetPairings()
        {
            logInfo("HomeKit", "Device id and pairings are deleted, restarting...");
            if (hap_reset_pairings() != HAP_SUCCESS)
            {
                // HAP not running
                const char* namespaces[] = {SdkMainNamespace, SdkControllerNamespace};
                for (auto ns : namespaces)
                {
                    nvs_handle_t handle;
                    if (nvs_open(ns, NVS_READWRITE, &handle) == ESP_OK)
                    {
                        nvs_erase_all(handle);
                        nvs_commit(handle);
                        nvs_close(handle);
                    }
                }
                delay(500);
                ESP.restart();
            }
        }
    } // namespace Pairing
} // namespace HomeKit

#endif

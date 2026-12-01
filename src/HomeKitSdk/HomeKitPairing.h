#pragma once
#if !defined(SMARTHOMEBRIDGE_DEVICESONLY) && !defined(OPENBUS_MATTER)

// Pairing data of the HomeKit bridge
//
// - Migration: the device id, the long-term keys and the paired controllers of HomeSpan (NVS namespace "HAP")
//   are taken over once into the keystore of the Espressif HomeKit SDK (namespaces "hap_main" / "hap_ctrl").
//   HomeKit sees the same accessory afterwards, a new pairing is not needed. The HomeSpan data is not deleted.
// - Cloning: export / import in the HomeSpan format ("Accessory data" / "Controller data", base64), so data of
//   devices with HomeSpan firmware can be used and the other way round.

#include <Arduino.h>

namespace HomeKit
{
    namespace Pairing
    {
        // Layouts of the HomeSpan NVS data (HAP.h / HomeSpan.h of HomeSpan 2.x)
        struct __attribute__((packed)) HomeSpanAccessory
        {
            uint8_t id[17];   // "XX:XX:XX:XX:XX:XX" without terminator
            uint8_t ltsk[64]; // Ed25519 secret key (seed + public key, libsodium format)
            uint8_t ltpk[32]; // Ed25519 public key
        };

        struct __attribute__((packed)) HomeSpanController
        {
            uint8_t allocated;
            uint8_t admin;
            uint8_t id[36];
            uint8_t ltpk[32];
        };

        static const uint8_t MaxControllers = 16;
        static const size_t AccessoryDataLength = 152;  // base64 of HomeSpanAccessory
        static const size_t ControllerDataLength = 96;  // base64 of HomeSpanController

        /// Takes over the HomeSpan pairing once. Must be called before hap_init().
        void migrateFromHomeSpan();

        /// Prints device id, configuration number and paired controllers
        void printInfo();
        /// Prints the pairing data for cloning (HomeSpan format) and the commands to import it
        void printExport();

        bool decodeAccessory(const char* base64, HomeSpanAccessory& accessory);
        bool decodeController(const char* base64, HomeSpanController& controller);
        /// Replaces device id, keys and controllers, the device must be restarted afterwards
        bool saveClone(const HomeSpanAccessory& accessory, const HomeSpanController* controllers, uint8_t count);

        /// HomeSpan incremented the configuration number when the accessory database changed (e.g. channels
        /// changed in the ETS), the SDK only on a firmware update. Call after hap_start().
        void updateConfigNumberOnDatabaseChange();

        /// Removes all controller pairings, the device id stays (HomeSpan command 'U'). HAP must be started.
        void unpairAll();
        /// Deletes device id and pairings and restarts (HomeSpan command 'H')
        void resetPairings();
    } // namespace Pairing
} // namespace HomeKit

#endif

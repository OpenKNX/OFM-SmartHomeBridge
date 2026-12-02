#if !defined(SMARTHOMEBRIDGE_DEVICESONLY) && defined(OPENBUS_MATTER)

#include "MatterBridge.h"
#include "MatterConvert.h"
#include "knxprod.h"
#include "NetworkModule.h"
#include "Switch/KnxChannelSwitch.h"
#include "Switch/MatterSwitch.h"
#include "Dimmer/KnxChannelDimmer.h"
#include "Dimmer/MatterDimmer.h"
#include "RGB/KnxChannelRGB.h"
#include "RGB/MatterRGB.h"
#include "Rolladen/KnxChannelRolladen.h"
#include "Rolladen/MatterRolladen.h"
#include "Jalousie/KnxChannelJalousie.h"
#include "Jalousie/MatterJalousie.h"
#include "DoorWindow/KnxChannelDoorWindow.h"
#include "DoorWindow/MatterDoorWindow.h"
#include "Display/KnxChannelDisplay.h"
#include "Display/MatterDisplay.h"
#include "Alarm/KnxChannelAlarm.h"
#include "Alarm/MatterAlarm.h"
#include "Thermostat/KnxChannelThermostat.h"
#include "Thermostat/MatterThermostat.h"
#include "Fan/KnxChannelFan.h"
#include "Fan/MatterFan.h"
#include "Lock/KnxChannelLock.h"
#include "Lock/MatterLock.h"
#include "Scene/KnxChannelScene.h"
#include "Scene/MatterScene.h"

#include <nvs.h>
#include <esp_mac.h>
#include <esp_random.h>
#include <esp_heap_caps.h>
#include <platform/CHIPDeviceLayer.h>
#include <esp_netif.h>
#include <esp_netif_net_stack.h>
#include <lwip/netif.h>
#include <lwip/pbuf.h>
#include <lwip/tcpip.h>
#include <esp_memory_utils.h>
#include <app/server/Server.h>
#include <credentials/GroupDataProvider.h>
#include <app/server/CommissioningWindowManager.h>
#include <qrcode.h>

using namespace esp_matter;
using namespace chip::app::Clusters;

#define MATTER_LOG "Matter"
#define NVS_RESERVED_ENTRIES (2 * 126 + 32) // free NVS entries kept when creating endpoints
#define PAIRING_WINDOW_S 300      // commissioning window of the web page / "mt open"
#define PAIRING_WINDOW_PROG_S 900 // in the KNX programming mode (CHIP maximum), opened again until the mode ends
// NVS namespace of the bridge: channel -> endpoint ("c<channel>"), setup passcode ("pc") and discriminator ("dc")
#define MATTER_NVS_NAMESPACE "obmatter"

// ArduinoMatter::_init() creates the node (endpoint 0) with the attribute and identification callbacks of the
// Arduino Matter library. It is protected and meant for the endpoint classes of the library.
class MatterNodeAccess : public ArduinoMatter
{
public:
    static void init() { _init(); }
};

// Locks the CHIP stack without waiting. The OpenBUS loop must not block while the CHIP task holds the lock for
// a long time (PASE/CASE crypto during commissioning and session setup).
class TryChipStackLock
{
    bool _locked = false;
    bool _owned = false;
public:
    TryChipStackLock()
    {
        auto& platform = chip::DeviceLayer::PlatformMgr();
        if (platform.IsChipStackLockedByCurrentThread())
            _locked = true; // already held by this task (e.g. called from completeEndpoint)
        else
            _owned = _locked = platform.TryLockChipStack();
    }
    ~TryChipStackLock()
    {
        if (_owned)
            chip::DeviceLayer::PlatformMgr().UnlockChipStack();
    }
    bool locked() { return _locked; }
};

// ---------------------------------------------------------------------------------------------------------------
// MatterBridgedDevice
// ---------------------------------------------------------------------------------------------------------------

MatterBridgedDevice::MatterBridgedDevice(MatterBridge* bridge, uint8_t channelIndex)
    : _bridge(bridge), _channelIndex(channelIndex)
{
}

void MatterBridgedDevice::registerAtBridge()
{
    // The endpoint is created by the bridge when the Matter stack runs (resume needs the stored endpoint ids)
    _bridge->registerDevice(this);
}

bool MatterBridgedDevice::updateAttribute(uint32_t clusterId, uint32_t attributeId, esp_matter_attr_val_t value)
{
    if (_device == nullptr)
        return false;
    // Lock first: the flag is read by attributeChangeCB, which runs with the lock held
    TryChipStackLock lock;
    if (!lock.locked())
    {
        _syncPending = true;
        _bridge->requestProcessing();
        return false;
    }
    _updating = true;
    esp_err_t err = attribute::update(getEndPointId(), clusterId, attributeId, &value);
    _updating = false;
    if (err != ESP_OK)
        logError(MATTER_LOG, "Update of 0x%04X/0x%04X on endpoint %u failed (%d)", (unsigned)clusterId, (unsigned)attributeId, getEndPointId(), err);
    return err == ESP_OK;
}

bool MatterBridgedDevice::updateServer(const std::function<void()>& update)
{
    if (_device == nullptr)
        return false;
    TryChipStackLock lock;
    if (!lock.locked())
    {
        _syncPending = true;
        _bridge->requestProcessing();
        return false;
    }
    _updating = true;
    update();
    _updating = false;
    return true;
}

bool MatterBridgedDevice::readAttribute(uint32_t clusterId, uint32_t attributeId, esp_matter_attr_val_t& value)
{
    if (_device == nullptr)
        return false;
    TryChipStackLock lock;
    if (!lock.locked())
        return false;
    attribute_t* attr = attribute::get(getEndPointId(), clusterId, attributeId);
    if (attr == nullptr)
        return false;
    return attribute::get_val(attr, &value) == ESP_OK;
}

void MatterBridgedDevice::deferPersistence(endpoint_t* endpoint, uint32_t clusterId, uint32_t attributeId)
{
    cluster_t* cluster = cluster::get(endpoint, clusterId);
    attribute_t* attr = cluster != nullptr ? attribute::get(cluster, attributeId) : nullptr;
    if (attr != nullptr)
        attribute::set_deferred_persistence(attr);
}

bool MatterBridgedDevice::attributeChangeCB(uint16_t endpoint_id, uint32_t cluster_id, uint32_t attribute_id, esp_matter_attr_val_t* val)
{
    if (_updating || val == nullptr || endpoint_id != getEndPointId())
        return true;
    if (isKnxAttribute(cluster_id, attribute_id))
        markPending();
    return true;
}

void MatterBridgedDevice::markPending()
{
    _changedAt = millis();
    _pending = true;
    _bridge->requestProcessing();
}

// ---------------------------------------------------------------------------------------------------------------
// MatterBridge
// ---------------------------------------------------------------------------------------------------------------

const std::string MatterBridge::name()
{
    return "MatterBridge";
}

static void setNvsU32(const char* key, uint32_t value)
{
    nvs_handle_t handle;
    if (nvs_open(MATTER_NVS_NAMESPACE, NVS_READWRITE, &handle) != ESP_OK)
        return;
    nvs_set_u32(handle, key, value);
    nvs_commit(handle);
    nvs_close(handle);
}

static bool getNvsU32(const char* key, uint32_t& value)
{
    nvs_handle_t handle;
    if (nvs_open(MATTER_NVS_NAMESPACE, NVS_READONLY, &handle) != ESP_OK)
        return false;
    bool ok = nvs_get_u32(handle, key, &value) == ESP_OK;
    nvs_close(handle);
    return ok;
}

static void eraseNvsKey(const char* key)
{
    nvs_handle_t handle;
    if (nvs_open(MATTER_NVS_NAMESPACE, NVS_READWRITE, &handle) != ESP_OK)
        return;
    if (nvs_erase_key(handle, key) == ESP_OK)
        nvs_commit(handle);
    nvs_close(handle);
}

static void channelKey(char (&key)[8], uint8_t channelIndex)
{
    snprintf(key, sizeof(key), "c%u", (unsigned)channelIndex);
}

// Copies an UTF-8 string, cut at a character boundary (a cut multi-byte character would be an invalid string)
static size_t copyUtf8(char* target, size_t targetSize, const char* source)
{
    size_t length = 0;
    if (source != nullptr)
    {
        length = strnlen(source, targetSize - 1);
        if (source[length] != 0)
        {
            // cut: go back to the start of the last (incomplete) character
            while (length > 0 && (((uint8_t)source[length]) & 0xC0) == 0x80)
                length--;
        }
        memcpy(target, source, length);
    }
    target[length] = 0;
    return length;
}

void MatterBridge::loadOrCreateSetupData(uint32_t& passcode, uint16_t& discriminator)
{
    uint32_t storedPasscode = 0;
    uint32_t storedDiscriminator = 0;
    if (getNvsU32("pc", storedPasscode) && MatterConvert::isValidPasscode(storedPasscode) && getNvsU32("dc", storedDiscriminator))
    {
        passcode = storedPasscode;
        discriminator = (uint16_t)(storedDiscriminator & 0x0FFF);
        return;
    }
    passcode = MatterConvert::passcodeFromRandom(esp_random());
    discriminator = MatterConvert::discriminatorFromRandom(esp_random());
    setNvsU32("pc", passcode);
    setNvsU32("dc", discriminator);
    logInfo(MATTER_LOG, "New setup data created");
}

void MatterBridge::initialize(SmartHomeBridgeModule* module)
{
    _module = module;

    // Node with root endpoint 0 (Arduino Matter library), aggregator endpoint 1 for the bridged devices
    MatterNodeAccess::init();
    _node = node::get();
    if (_node == nullptr)
    {
        logError(MATTER_LOG, "Node not created");
        return;
    }
    endpoint::aggregator::config_t aggregatorConfig;
    endpoint_t* aggregator = endpoint::aggregator::create(_node, &aggregatorConfig, ENDPOINT_FLAG_NONE, nullptr);
    if (aggregator == nullptr)
    {
        logError(MATTER_LOG, "Aggregator not created");
        _node = nullptr;
        return;
    }
    _aggregatorEndpointId = endpoint::get_id(aggregator);

    uint32_t passcode;
    uint16_t discriminator;
    loadOrCreateSetupData(passcode, discriminator);
    Matter.setSetupPasscode(passcode);
    Matter.setSetupDiscriminator(discriminator);
    Matter.setVendorName("OpenBUS");
    Matter.setProductName(module->getDevicTypeName());
    Matter.setDeviceName(module->getNameInUTF8());
    uint8_t mac[6];
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    char serial[13];
    snprintf(serial, sizeof(serial), "%02X%02X%02X%02X%02X%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    Matter.setSerialNumber(serial);
    // Commissioning on the IP network, Bluetooth is not part of the firmware
    Matter.setBLECommissioningEnabled(false);
}

SwitchBridge* MatterBridge::createSwitch(KnxChannelSwitch& channel, uint8_t _channelIndex, uint8_t deviceType)
{
    if (_node == nullptr)
        return nullptr;
    auto device = new MatterSwitch(this, _channelIndex);
    channel.add(device);
    return device;
}

DimmerBridge* MatterBridge::createDimmer(KnxChannelDimmer& channel, uint8_t _channelIndex, uint8_t deviceType)
{
    if (_node == nullptr)
        return nullptr;
    auto device = new MatterDimmer(this, _channelIndex);
    channel.add(device);
    return device;
}

RGBBridge* MatterBridge::createRGB(KnxChannelRGB& channel, uint8_t _channelIndex, uint8_t deviceType)
{
    if (_node == nullptr)
        return nullptr;
    auto device = new MatterRGB(this, _channelIndex);
    channel.add(device);
    return device;
}

RolladenBridge* MatterBridge::createJalousien(KnxChannelJalousie& channel, uint8_t _channelIndex, uint8_t deviceType)
{
    if (_node == nullptr)
        return nullptr;
    auto device = new MatterJalousie(this, _channelIndex);
    channel.add(device);
    return device;
}

RolladenBridge* MatterBridge::createRolladen(KnxChannelRolladen& channel, uint8_t _channelIndex, uint8_t deviceType)
{
    if (_node == nullptr)
        return nullptr;
    auto device = new MatterRolladen(this, _channelIndex);
    channel.add(device);
    return device;
}

DoorWindowBridge* MatterBridge::createDoorWindow(KnxChannelDoorWindow& channel, uint8_t _channelIndex, uint8_t deviceType)
{
    if (_node == nullptr)
        return nullptr;
    auto device = new MatterDoorWindow(this, _channelIndex);
    channel.add(device);
    return device;
}

DeviceBridge* MatterBridge::createDisplay(KnxChannelDisplay& channel, uint8_t _channelIndex, uint8_t deviceType)
{
    // only temperature, humidity and lux have a Matter device type (as in HomeKit)
    if (_node == nullptr || !MatterDisplay::isSupported(channel.getDisplayType()))
        return nullptr;
    auto device = new MatterDisplay(this, _channelIndex, channel.getDisplayType());
    channel.add(device);
    return device;
}

AlarmBridge* MatterBridge::createSensor(KnxChannelAlarm& channel, uint8_t _channelIndex, uint8_t deviceType)
{
    if (_node == nullptr)
        return nullptr;
    auto device = new MatterAlarm(this, _channelIndex, channel.getAlarmType());
    channel.add(device);
    return device;
}

ThermostatBridge* MatterBridge::createThermostat(KnxChannelThermostat& channel, uint8_t _channelIndex, uint8_t deviceType)
{
    if (_node == nullptr)
        return nullptr;
    auto device = new MatterThermostatDevice(this, _channelIndex);
    channel.add(device);
    return device;
}

FanBridge* MatterBridge::createFan(KnxChannelFan& channel, uint8_t _channelIndex, uint8_t deviceType)
{
    if (_node == nullptr)
        return nullptr;
    auto device = new MatterFanDevice(this, _channelIndex);
    channel.add(device);
    return device;
}

LockBridge* MatterBridge::createLock(KnxChannelLock& channel, uint8_t _channelIndex, uint8_t deviceType)
{
    if (_node == nullptr)
        return nullptr;
    auto device = new MatterLock(this, _channelIndex);
    channel.add(device);
    return device;
}

SceneBridge* MatterBridge::createScene(KnxChannelScene& channel, uint8_t _channelIndex, uint8_t deviceType)
{
    if (_node == nullptr)
        return nullptr;
    auto device = new MatterScene(this, _channelIndex);
    channel.add(device);
    return device;
}

void MatterBridge::registerDevice(MatterBridgedDevice* device)
{
    _devices.push_back(device);
    if (_started)
    {
        device->_device = resumeEndpoint(device);
        if (device->_device == nullptr)
        {
#ifndef OPENBUS_ETS_MOCK
            removeStaleEndpoints();
#endif
            device->_device = createEndpoint(device);
        }
        completeEndpoint(device);
    }
}

void MatterBridge::unregisterDevice(MatterBridgedDevice* device)
{
    _devices.remove(device);
    if (device->_device != nullptr)
    {
        // permanent removal: endpoint, stored endpoint info and channel key
        lock::ScopedChipStackLock lock(portMAX_DELAY);
        esp_matter_bridge::remove_device(device->_device);
        device->_device = nullptr;
        char key[8];
        channelKey(key, device->channelIndex());
        eraseNvsKey(key);
    }
}

esp_err_t MatterBridge::deviceTypeCallback(endpoint_t* endpoint, uint32_t deviceTypeId, void* privData)
{
    // privData is the MatterEndPoint of the device (the Arduino callbacks cast it to MatterEndPoint*)
    if (privData == nullptr)
        return ESP_ERR_NOT_FOUND; // stale endpoint without channel: resume fails, esp_matter_bridge removes it
    auto device = static_cast<MatterBridgedDevice*>(static_cast<MatterEndPoint*>(privData));
    if (deviceTypeId != device->matterDeviceTypeId())
        return ESP_ERR_INVALID_STATE; // device type of the channel changed: resume fails, a new endpoint is created
    return device->addDeviceType(endpoint);
}

// Endpoint stored for the channel, with the same device type. After esp_matter::start() only: resume needs the
// endpoint id counter of the node from the NVS.
esp_matter_bridge::device_t* MatterBridge::resumeEndpoint(MatterBridgedDevice* device)
{
    char key[8];
    channelKey(key, device->channelIndex());
    uint32_t stored = 0;
    if (!getNvsU32(key, stored))
        return nullptr;
    uint16_t endpointId = (uint16_t)(stored & 0xFFFF);
    uint16_t signature = (uint16_t)(stored >> 16);
    lock::ScopedChipStackLock lock(portMAX_DELAY);
    if (signature != 0 && signature != configSignature(device))
    {
        // same Matter device type, other variant (e.g. Rolladen -> Jalousie): new endpoint, the old one is removed
        logInfo(MATTER_LOG, "Device %u: configuration changed, endpoint %u replaced", device->channelIndex() + 1, (unsigned)endpointId);
        if (esp_matter_bridge::resume_device(_node, endpointId, nullptr) == nullptr)
            esp_matter_bridge::erase_bridged_device_info(endpointId);
        eraseNvsKey(key);
        return nullptr;
    }
    esp_matter_bridge::device_t* bridged = esp_matter_bridge::resume_device(_node, endpointId, static_cast<MatterEndPoint*>(device));
    if (bridged == nullptr)
    {
        // removed by esp_matter_bridge (other device type), a new endpoint is created
        eraseNvsKey(key);
        logInfo(MATTER_LOG, "Device %u: endpoint %u not resumed", device->channelIndex() + 1, (unsigned)endpointId);
    }
    else if (signature == 0)
        setNvsU32(key, endpointId | ((uint32_t)configSignature(device) << 16)); // stored before the signature existed
    return bridged;
}

// ETS device type and variant of the channel (never 0 for a configured channel)
uint16_t MatterBridge::configSignature(MatterBridgedDevice* device)
{
    uint8_t _channelIndex = device->channelIndex(); // used by the ParamBRI_ macro
    return (uint16_t)(((uint16_t)ParamBRI_CHDeviceType << 8) | device->matterVariant()) | 0x8000;
}

esp_matter_bridge::device_t* MatterBridge::createEndpoint(MatterBridgedDevice* device)
{
    // The Arduino core erases the whole NVS partition at boot when no page is free (fabrics, keys, endpoints and
    // pairing code are lost). A new endpoint needs about 12 entries: keep two pages (2 * 126 entries) for the NVS
    // garbage collection, fabrics and attribute updates.
    nvs_stats_t nvs;
    if (nvs_get_stats(NVS_DEFAULT_PART_NAME, &nvs) == ESP_OK && nvs.free_entries < NVS_RESERVED_ENTRIES)
    {
        _notExported++;
        logError(MATTER_LOG, "Device %u: no endpoint, NVS almost full (%u entries free)", device->channelIndex() + 1, (unsigned)nvs.free_entries);
        return nullptr;
    }
    lock::ScopedChipStackLock lock(portMAX_DELAY);
    esp_matter_bridge::device_t* bridged = esp_matter_bridge::create_device(_node, _aggregatorEndpointId, device->matterDeviceTypeId(), static_cast<MatterEndPoint*>(device));
    if (bridged == nullptr)
    {
        _notExported++;
        logError(MATTER_LOG, "Device %u: no endpoint (limit %d devices)", device->channelIndex() + 1, MAX_BRIDGED_DEVICE_COUNT);
        return nullptr;
    }
    char key[8];
    channelKey(key, device->channelIndex());
    // low 16 bit endpoint id, high 16 bit configuration signature
    setNvsU32(key, bridged->persistent_info.device_endpoint_id | ((uint32_t)configSignature(device) << 16));
    return bridged;
}

// Label, unique id, enable (reports the endpoint to the controllers)
void MatterBridge::completeEndpoint(MatterBridgedDevice* device)
{
    esp_matter_bridge::device_t* bridged = device->_device;
    if (bridged == nullptr)
        return;
    lock::ScopedChipStackLock lock(portMAX_DELAY);
    uint16_t id = endpoint::get_id(bridged->endpoint);
    device->setEndPointId(id);

    bool relabel = false;
    char label[cluster::bridged_device_basic_information::k_max_node_label_length + 1] = {};
    size_t length = 0;
    cluster_t* basic = cluster::get(bridged->endpoint, BridgedDeviceBasicInformation::Id);
    if (basic != nullptr)
    {
        KnxChannelBase* channel = _module->getChannel(device->channelIndex());
        length = copyUtf8(label, sizeof(label), channel != nullptr ? channel->getNameInUTF8() : nullptr);
        attribute_t* nodeLabel = attribute::get(basic, BridgedDeviceBasicInformation::Attributes::NodeLabel::Id);
        if (nodeLabel == nullptr)
            cluster::bridged_device_basic_information::attribute::create_node_label(basic, label, length);
        // resumed endpoint: enable() restores the stored label (old channel name), it is set again after enable
        relabel = true;
        attribute_t* uniqueId = attribute::get(basic, BridgedDeviceBasicInformation::Attributes::UniqueID::Id);
        if (uniqueId != nullptr)
        {
            uint8_t mac[6];
            esp_read_mac(mac, ESP_MAC_WIFI_STA);
            char unique[cluster::bridged_device_basic_information::k_max_unique_id_length + 1];
            snprintf(unique, sizeof(unique), "%02X%02X%02X%02X%02X%02X-%u", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5], (unsigned)device->channelIndex() + 1);
            esp_matter_attr_val_t val = esp_matter_char_str(unique, strlen(unique));
            attribute::set_val(uniqueId, &val);
        }
    }
    endpoint::enable(bridged->endpoint);
    if (relabel)
    {
        // after enable: update() stores and reports the name (set_val before enable was replaced by the stored value)
        esp_matter_attr_val_t val = esp_matter_char_str(label, length);
        attribute::update(id, BridgedDeviceBasicInformation::Id, BridgedDeviceBasicInformation::Attributes::NodeLabel::Id, &val);
    }
    // the KNX state may differ from the values restored from the NVS
    device->pushState();
    logInfo(MATTER_LOG, "Device %u: endpoint %u (%s)", device->channelIndex() + 1, id, device->matterTypeName());
}

// Endpoints of the bridge without a device (channel deleted or disabled in the ETS)
void MatterBridge::removeStaleEndpoints()
{
    {
        lock::ScopedChipStackLock lock(portMAX_DELAY);
        uint16_t ids[MAX_BRIDGED_DEVICE_COUNT];
        if (esp_matter_bridge::get_bridged_endpoint_ids(ids) == ESP_OK)
        {
            for (size_t i = 0; i < MAX_BRIDGED_DEVICE_COUNT; i++)
            {
                uint16_t id = ids[i];
                if (id == chip::kInvalidEndpointId)
                    continue;
                bool used = false;
                for (auto it = _devices.begin(); it != _devices.end() && !used; ++it)
                    used = (*it)->_device != nullptr && (*it)->_device->persistent_info.device_endpoint_id == id;
                if (used)
                    continue;
                logInfo(MATTER_LOG, "Remove endpoint %u without device", id);
                // resume without device: the device type callback fails and esp_matter_bridge removes the endpoint
                if (esp_matter_bridge::resume_device(_node, id, nullptr) == nullptr)
                    esp_matter_bridge::erase_bridged_device_info(id);
            }
        }
    }
    // channel keys without exported device
    nvs_iterator_t it = nullptr;
    esp_err_t err = nvs_entry_find(NVS_DEFAULT_PART_NAME, MATTER_NVS_NAMESPACE, NVS_TYPE_U32, &it);
    char obsolete[16][8];
    uint8_t obsoleteCount = 0;
    while (err == ESP_OK && it != nullptr)
    {
        nvs_entry_info_t info;
        nvs_entry_info(it, &info);
        if (info.key[0] == 'c' && obsoleteCount < 16)
        {
            unsigned channel = (unsigned)atoi(info.key + 1);
            bool used = false;
            for (auto d = _devices.begin(); d != _devices.end() && !used; ++d)
                used = (*d)->_device != nullptr && (*d)->channelIndex() == channel;
            if (!used)
                strlcpy(obsolete[obsoleteCount++], info.key, sizeof(obsolete[0]));
        }
        err = nvs_entry_next(&it);
    }
    nvs_release_iterator(it);
    for (uint8_t i = 0; i < obsoleteCount; i++)
        eraseNvsKey(obsolete[i]);
}

void MatterBridge::start(SmartHomeBridgeModule* module)
{
    BridgeBase::start(module);
    if (_node == nullptr)
        return;

    Matter.begin();
    if (!esp_matter::is_started())
    {
        logError(MATTER_LOG, "Matter start failed");
        return;
    }
    if (esp_matter_bridge::initialize(_node, deviceTypeCallback) != ESP_OK)
    {
        logError(MATTER_LOG, "Bridge init failed");
        return;
    }
    _started = true;
    _notExported = 0;
    // 1. resume the stored endpoints, 2. remove the stale ones (frees places in the bridge table),
    // 3. create the endpoints of new channels
    for (auto it = _devices.begin(); it != _devices.end(); ++it)
        (*it)->_device = resumeEndpoint(*it);
#ifndef OPENBUS_ETS_MOCK
    removeStaleEndpoints();
#else
    // ETS mock (test build): the endpoints of the channels the mock does not use stay stored and come back with
    // the same ids when the normal firmware runs again; only the channels of the mock get endpoints of their own
    logInfo(MATTER_LOG, "ETS mock: stale endpoints are kept");
#endif
    for (auto it = _devices.begin(); it != _devices.end(); ++it)
        if ((*it)->_device == nullptr)
            (*it)->_device = createEndpoint(*it);
    for (auto it = _devices.begin(); it != _devices.end(); ++it)
        completeEndpoint(*it);
    printStatus();
}

bool MatterBridge::isPairingOpen()
{
    if (!_started)
        return false;
    lock::ScopedChipStackLock lock(portMAX_DELAY);
    return chip::Server::GetInstance().GetCommissioningWindowManager().IsCommissioningWindowOpen();
}

void MatterBridge::openPairing(uint16_t seconds)
{
    if (!_started)
        return;
    lock::ScopedChipStackLock lock(portMAX_DELAY);
    auto& commissionMgr = chip::Server::GetInstance().GetCommissioningWindowManager();
    if (commissionMgr.IsCommissioningWindowOpen())
        return;
    CHIP_ERROR err = commissionMgr.OpenBasicCommissioningWindow(chip::System::Clock::Seconds16(seconds));
    if (err == CHIP_NO_ERROR)
        logInfo(MATTER_LOG, "Pairing open (%u s)", (unsigned)seconds);
    else if (!_progMode)
        logError(MATTER_LOG, "Pairing not opened: %s", err.AsString()); // in the programming mode: retried every second
}

void MatterBridge::closePairing()
{
    if (!_started)
        return;
    lock::ScopedChipStackLock lock(portMAX_DELAY);
    auto& commissionMgr = chip::Server::GetInstance().GetCommissioningWindowManager();
    if (!commissionMgr.IsCommissioningWindowOpen())
        return;
    commissionMgr.CloseCommissioningWindow();
    logInfo(MATTER_LOG, "Pairing closed");
}

// Web page: pairing for PAIRING_WINDOW_S, independent of the KNX programming mode (in the programming mode the
// window stays open anyway)
void MatterBridge::togglePairing()
{
    if (_progMode)
        return;
    if (isPairingOpen())
        closePairing();
    else
        openPairing(PAIRING_WINDOW_S);
}

// esp_qrcode_generate() hands the result only to a callback without context
static std::string* sQrSvg = nullptr;

static void qrToSvg(esp_qrcode_handle_t qrcode)
{
    const int size = esp_qrcode_get_size(qrcode);
    const int border = 4; // quiet zone
    char buffer[24];
    snprintf(buffer, sizeof(buffer), "0 0 %d %d", size + 2 * border, size + 2 * border);
    *sQrSvg += "<svg xmlns='http://www.w3.org/2000/svg' width='180' height='180' shape-rendering='crispEdges' viewBox='";
    *sQrSvg += buffer;
    *sQrSvg += "'><rect width='100%' height='100%' fill='#fff'/><path fill='#000' d='";
    for (int y = 0; y < size; y++)
        for (int x = 0; x < size; x++)
            if (esp_qrcode_get_module(qrcode, x, y))
            {
                snprintf(buffer, sizeof(buffer), "M%d %dh1v1h-1z", x + border, y + border);
                *sQrSvg += buffer;
            }
    *sQrSvg += "'/></svg>";
}

// QR code of the onboarding payload ("MT:...") as inline SVG
std::string MatterBridge::pairingQrSvg()
{
    // the Arduino Matter library returns only the link to the CHIP QR code page, the payload is its data parameter
    std::string url = Matter.getOnboardingQRCodeUrl().c_str();
    size_t pos = url.find("data=");
    if (pos == std::string::npos)
        return "";
    std::string payload;
    for (size_t i = pos + 5; i < url.size() && url[i] != '&'; i++)
    {
        if (url[i] == '%' && i + 2 < url.size())
        {
            payload += (char)strtol(url.substr(i + 1, 2).c_str(), nullptr, 16);
            i += 2;
        }
        else
            payload += url[i];
    }
    std::string svg;
    sQrSvg = &svg;
    esp_qrcode_config_t config = ESP_QRCODE_CONFIG_DEFAULT();
    config.display_func = qrToSvg;
    config.max_qrcode_version = 5;
    config.qrcode_ecc_level = ESP_QRCODE_ECC_MED;
    esp_qrcode_generate(&config, payload.c_str());
    sQrSvg = nullptr;
    return svg;
}

void MatterBridge::requestProcessing()
{
    _processingRequested = true;
}

void MatterBridge::loop()
{
    // Pairing stays open as long as the KNX programming mode is on (PROG button, ETS, console). The window is opened
    // again when it ends (timeout, controller paired).
    if (_started)
    {
        bool progMode = knx.progMode();
        if (progMode != _progMode)
        {
            _progMode = progMode;
            _pairingCheckAt = millis();
            if (progMode)
                openPairing(PAIRING_WINDOW_PROG_S);
            else
                closePairing();
        }
        else if (progMode && millis() - _pairingCheckAt >= 1000)
        {
            _pairingCheckAt = millis();
            openPairing(PAIRING_WINDOW_PROG_S); // no-op while open
        }
    }
    if (!_processingRequested)
        return;
    _processingRequested = false;
    uint32_t now = millis();
    for (auto it = _devices.begin(); it != _devices.end(); ++it)
    {
        MatterBridgedDevice* device = *it;
        if (device->_syncPending)
        {
            // KNX -> Matter update was not possible (CHIP stack busy), pushState() sets the flag again if needed
            device->_syncPending = false;
            device->pushState();
        }
        if (device->_pending)
        {
            if (now - device->_changedAt < device->settleTimeMs())
            {
                _processingRequested = true; // not settled yet
                continue;
            }
            device->_pending = false;
            if (!device->processPending())
            {
                device->_pending = true; // CHIP stack busy, again in the next loop
                _processingRequested = true;
            }
        }
    }
}

uint16_t MatterBridge::exportedCount()
{
    uint16_t exported = 0;
    for (auto it = _devices.begin(); it != _devices.end(); ++it)
        if ((*it)->isExported())
            exported++;
    return exported;
}

uint8_t MatterBridge::fabricCount()
{
    if (!esp_matter::is_started())
        return 0;
    lock::ScopedChipStackLock lock(portMAX_DELAY);
    return chip::Server::GetInstance().GetFabricTable().FabricCount();
}

void MatterBridge::printStatus()
{
    uint8_t fabrics = fabricCount();
    logInfo(MATTER_LOG, "Stack %s, commissioned: %s, fabrics: %u, online: %s",
            esp_matter::is_started() ? "started" : "not started",
            fabrics > 0 ? "yes" : "no", (unsigned)fabrics,
            Matter.isOnline() ? "yes" : "no");
    logInfo(MATTER_LOG, "Devices: %u exported, %u not exported (limit %d)", exportedCount(), _notExported, MAX_BRIDGED_DEVICE_COUNT);
    if (esp_matter::is_started())
    {
        logInfo(MATTER_LOG, "Manual pairing code: %s", Matter.getManualPairingCode().c_str());
        logInfo(MATTER_LOG, "QR code: %s", Matter.getOnboardingQRCodeUrl().c_str());
    }
}

void MatterBridge::printEndpoints()
{
    logInfo(MATTER_LOG, "Aggregator: endpoint %u", _aggregatorEndpointId);
    for (auto it = _devices.begin(); it != _devices.end(); ++it)
    {
        MatterBridgedDevice* device = *it;
        KnxChannelBase* channel = _module != nullptr ? _module->getChannel(device->channelIndex()) : nullptr;
        if (device->isExported())
            logInfo(MATTER_LOG, "Device %u: endpoint %u %s '%s'", device->channelIndex() + 1, device->getEndPointId(), device->matterTypeName(), channel != nullptr ? channel->getNameInUTF8() : "");
        else
            logInfo(MATTER_LOG, "Device %u: not exported %s", device->channelIndex() + 1, device->matterTypeName());
    }
}

void MatterBridge::printMemory()
{
    logInfo(MATTER_LOG, "Internal heap: free %u, min %u, largest block %u",
            (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
            (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL),
            (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
    logInfo(MATTER_LOG, "Internal 8 bit (DRAM): free %u, min %u, largest block %u",
            (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
            (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
            (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    logInfo(MATTER_LOG, "DMA capable: free %u, largest block %u",
            (unsigned)heap_caps_get_free_size(MALLOC_CAP_DMA), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_DMA));
    nvs_stats_t nvs;
    if (nvs_get_stats(NVS_DEFAULT_PART_NAME, &nvs) == ESP_OK)
        logInfo(MATTER_LOG, "NVS: used %u, free %u, total %u entries, namespaces %u",
                (unsigned)nvs.used_entries, (unsigned)nvs.free_entries, (unsigned)nvs.total_entries, (unsigned)nvs.namespace_count);
    logInfo(MATTER_LOG, "PSRAM: free %u, min %u",
            (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
            (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_SPIRAM));
}

void MatterBridge::factoryReset()
{
    logInfo(MATTER_LOG, "Matter factory reset, restarting...");
    esp_matter_bridge::factory_reset();
    nvs_handle_t handle;
    if (nvs_open(MATTER_NVS_NAMESPACE, NVS_READWRITE, &handle) == ESP_OK)
    {
        nvs_erase_all(handle);
        nvs_commit(handle);
        nvs_close(handle);
    }
    // erases the Matter data (fabrics, keys, endpoint counter) and restarts
    esp_matter::factory_reset();
}

bool MatterBridge::processCommand(const std::string cmd, bool diagnoseKo)
{
    if (cmd == "mt")
    {
        printStatus();
        return true;
    }
    if (cmd == "mt code")
    {
        if (esp_matter::is_started())
        {
            logInfo(MATTER_LOG, "Manual pairing code: %s", Matter.getManualPairingCode().c_str());
            logInfo(MATTER_LOG, "QR code: %s", Matter.getOnboardingQRCodeUrl().c_str());
        }
        else
            logInfo(MATTER_LOG, "Matter not started");
        return true;
    }
    if (cmd == "mt ep")
    {
        printEndpoints();
        return true;
    }
    if (cmd == "mt net")
    {
        // network diagnostics of the WiFi / Ethernet interfaces (IPv6 MTU, addresses)
        const char* keys[] = {"WIFI_STA_DEF", "ETH_DEF"};
        for (const char* key : keys)
        {
            esp_netif_t* netif = esp_netif_get_handle_from_ifkey(key);
            if (netif == nullptr)
                continue;
            struct netif* lwip = (struct netif*)esp_netif_get_netif_impl(netif);
            if (lwip == nullptr)
                continue;
            logInfo(MATTER_LOG, "%s: mtu %u, mtu6 %u, flags 0x%02X", key, lwip->mtu, netif_mtu6(lwip), lwip->flags);
            for (int i = 0; i < LWIP_IPV6_NUM_ADDRESSES; i++)
                if (!ip6_addr_isinvalid(netif_ip6_addr_state(lwip, i)))
                    logInfo(MATTER_LOG, "  %s state 0x%02X", ip6addr_ntoa(netif_ip6_addr(lwip, i)), netif_ip6_addr_state(lwip, i));
        }
        return true;
    }
    if (cmd.rfind("mt pbuf ", 0) == 0)
    {
        // diagnostics: where lwIP and malloc place buffers of this size (internal / PSRAM)
        size_t size = (size_t)atoi(cmd.c_str() + 8);
        LOCK_TCPIP_CORE();
        struct pbuf* ram = pbuf_alloc(PBUF_IP, size, PBUF_RAM);
        struct pbuf* pool = pbuf_alloc(PBUF_IP, size, PBUF_POOL);
        UNLOCK_TCPIP_CORE();
        void* m = malloc(size);
        logInfo(MATTER_LOG, "size %u: PBUF_RAM %p %s, PBUF_POOL %p %s chained %d, malloc %p %s", (unsigned)size,
                ram ? ram->payload : nullptr, ram && esp_ptr_external_ram(ram->payload) ? "PSRAM" : "internal",
                pool ? pool->payload : nullptr, pool && esp_ptr_external_ram(pool->payload) ? "PSRAM" : "internal", pool && pool->next ? 1 : 0,
                m, esp_ptr_external_ram(m) ? "PSRAM" : "internal");
        free(m);
        LOCK_TCPIP_CORE();
        if (ram) pbuf_free(ram);
        if (pool) pbuf_free(pool);
        UNLOCK_TCPIP_CORE();
        return true;
    }
    if (cmd == "mt nvs")
    {
        // diagnostics: NVS entries per namespace
        char names[24][16];
        uint16_t counts[24];
        uint8_t n = 0;
        nvs_iterator_t it = nullptr;
        esp_err_t err = nvs_entry_find(NVS_DEFAULT_PART_NAME, nullptr, NVS_TYPE_ANY, &it);
        while (err == ESP_OK && it != nullptr)
        {
            nvs_entry_info_t info;
            nvs_entry_info(it, &info);
            uint8_t i = 0;
            while (i < n && strcmp(names[i], info.namespace_name) != 0)
                i++;
            if (i == n && n < 24)
            {
                strlcpy(names[n], info.namespace_name, sizeof(names[n]));
                counts[n++] = 0;
            }
            if (i < n)
                counts[i]++;
            err = nvs_entry_next(&it);
        }
        nvs_release_iterator(it);
        for (uint8_t i = 0; i < n; i++)
            logInfo(MATTER_LOG, "NVS %-16s %u keys", names[i], counts[i]);
        return true;
    }
    if (cmd == "mt mem")
    {
        printMemory();
        return true;
    }
    if (cmd == "mt fabric")
    {
        // diagnostics: fabric table, IPK and the keys of the CHIP storage
        if (_started)
        {
            lock::ScopedChipStackLock lock(portMAX_DELAY);
            for (const auto& fi : chip::Server::GetInstance().GetFabricTable())
            {
                chip::Crypto::P256PublicKey root;
                bool rootOk = fi.FetchRootPubkey(root) == CHIP_NO_ERROR;
                chip::Credentials::GroupDataProvider::KeySet keySet;
                CHIP_ERROR ipkErr = chip::Credentials::GetGroupDataProvider()->GetIpkKeySet(fi.GetFabricIndex(), keySet);
                logInfo(MATTER_LOG, "fabric %u: fabricId %llu nodeId %llu vendor 0x%04X root %s %02X%02X%02X%02X ipk %s keys %u",
                        fi.GetFabricIndex(), (unsigned long long)fi.GetFabricId(), (unsigned long long)fi.GetNodeId(),
                        (unsigned)fi.GetVendorId(), rootOk ? "ok" : "ERR", root.ConstBytes()[1], root.ConstBytes()[2],
                        root.ConstBytes()[3], root.ConstBytes()[4], ipkErr.AsString(), ipkErr == CHIP_NO_ERROR ? keySet.num_keys_used : 0);
            }
        }
        std::string keys;
        nvs_iterator_t it = nullptr;
        esp_err_t err = nvs_entry_find(NVS_DEFAULT_PART_NAME, "CHIP_KVS", NVS_TYPE_ANY, &it);
        while (err == ESP_OK && it != nullptr)
        {
            nvs_entry_info_t info;
            nvs_entry_info(it, &info);
            keys += info.key;
            keys += ' ';
            err = nvs_entry_next(&it);
        }
        nvs_release_iterator(it);
        logInfo(MATTER_LOG, "CHIP_KVS: %s", keys.c_str());
        return true;
    }
    if (cmd == "mt open")
    {
        openPairing(PAIRING_WINDOW_S);
        return true;
    }
    if (cmd == "mt reset")
    {
        factoryReset();
        return true;
    }
    return false;
}

void MatterBridge::showHelp()
{
    openbus.console.printHelpLine("mt", "Matter status, pairing code");
    openbus.console.printHelpLine("mt code", "Matter manual pairing code and QR code link");
    openbus.console.printHelpLine("mt ep", "Matter endpoints of the devices");
    openbus.console.printHelpLine("mt mem", "Internal heap and PSRAM");
    openbus.console.printHelpLine("mt fabric", "Matter fabrics, IPK and stored CHIP keys (diagnostics)");
    openbus.console.printHelpLine("mt net", "Network interfaces: MTU, IPv6 MTU and addresses");
    openbus.console.printHelpLine("mt open", "Open the Matter commissioning window for 5 minutes (web page: same; KNX programming mode: as long as it is on)");
    openbus.console.printHelpLine("mt reset", "Matter factory reset: delete fabrics and endpoints, restart");
}

static void appendHtmlEscaped(std::string& html, const char* text)
{
    for (const char* c = text; c != nullptr && *c != 0; c++)
    {
        switch (*c)
        {
        case '<': html += "&lt;"; break;
        case '>': html += "&gt;"; break;
        case '&': html += "&amp;"; break;
        case '\'': html += "&#39;"; break;
        case '"': html += "&quot;"; break;
        default: html += *c;
        }
    }
}

void MatterBridge::registerWebPages()
{
#ifdef OPENBUS_WEBSERVER
    openbusNetwork.webserver.addMenuItem("Matter", "/matter", 50);
    openbusNetwork.webserver.addRoute(OpenBUS::Network::WEB_GET, "/matter", [this](OpenBUS::Network::WebRequest&, OpenBUS::Network::WebResponse& res) {
        std::string html = "<div class='container'>";
        html += "<h1 style='margin-bottom:0.75em;'>Matter</h1>";
        // top: information and pairing button left, QR code (pairing open) in the free area on the right
        bool open = isPairingOpen();
        html += "<div style='display:flex;flex-wrap:wrap;gap:2em;align-items:flex-start'><div style='flex:1 1 24em'>";
        getInformation(html);
        if (_started)
        {
            html += "<h3>Pairing</h3>";
            html += "<form method='post' action='/matter/pairing'><button type='submit' aria-pressed='";
            html += open ? "true' style='box-shadow:inset 0 3px 8px rgba(0,0,0,.5);filter:brightness(.8)'" : "false'";
            html += _progMode ? " disabled>" : ">";
            html += "Pairing</button></form><p class='meta'>";
            if (open)
                html += "Pairing aktiv: in der App (z. B. Apple Home) den QR-Code scannen oder den Kopplungscode eingeben. ";
            if (_progMode)
                html += "Der KNX-Programmiermodus ist an: Das Pairing bleibt aktiv, bis er endet.";
            else if (open)
                html += "Erneut drücken beendet das Pairing.";
            else
                html += "Öffnet das Pairing für " + std::to_string(PAIRING_WINDOW_S / 60) + " Minuten. "
                        "Im KNX-Programmiermodus (PROG-Taste) ist das Pairing immer aktiv.";
            html += "</p>";
        }
        html += "</div>";
        if (open)
        {
            html += "<div style='text-align:center;margin-left:auto'>" + pairingQrSvg() + "<br><b>";
            html += Matter.getManualPairingCode().c_str();
            html += "</b></div>";
        }
        html += "</div>";
        if (_started)
        {
            // reload when the state changes (end of the window, programming mode, controller paired)
            html += "<script>(function(){var o=";
            html += open ? "true" : "false";
            html += ";setInterval(function(){fetch('/matter/pairing').then(function(r){return r.json();}).then(function(j){if(j.open!==o)location.reload();}).catch(function(){});},3000);})();</script>";
            html += "<h3>Geräte</h3><table><tr><th>Kanal</th><th>Endpoint</th><th>Typ</th><th>Name</th></tr>";
            for (auto it = _devices.begin(); it != _devices.end(); ++it)
            {
                MatterBridgedDevice* device = *it;
                KnxChannelBase* channel = _module->getChannel(device->channelIndex());
                html += "<tr><td>" + std::to_string(device->channelIndex() + 1) + "</td><td>";
                html += device->isExported() ? std::to_string(device->getEndPointId()) : std::string("-");
                html += "</td><td>";
                html += device->matterTypeName();
                html += "</td><td>";
                appendHtmlEscaped(html, channel != nullptr ? channel->getNameInUTF8() : "");
                html += "</td></tr>";
            }
            html += "</table>";
        }
        html += "</div>";
        res.setLayout(true);
        res.setActiveMenu("/matter");
        res.send(html.c_str());
    });
    openbusNetwork.webserver.addRoute(OpenBUS::Network::WEB_GET, "/matter/pairing", [this](OpenBUS::Network::WebRequest&, OpenBUS::Network::WebResponse& res) {
        res.setContentType("application/json");
        res.sendStatic(isPairingOpen() ? "{\"open\":true}" : "{\"open\":false}");
    });
    openbusNetwork.webserver.addRoute(OpenBUS::Network::WEB_POST, "/matter/pairing", [this](OpenBUS::Network::WebRequest&, OpenBUS::Network::WebResponse& res) {
        togglePairing();
        res.setStatus(303);
        res.setHeader("Location", "/matter");
        res.send("");
    });
#endif
}

void MatterBridge::getInformation(std::string& result)
{
    result += "<h3>Matter Bridge</h3><p>";
    if (!_started)
    {
        result += "Matter nicht gestartet</p>";
        return;
    }
    uint8_t fabrics = fabricCount();
    result += "Gekoppelt: ";
    result += fabrics > 0 ? "ja" : "nein";
    result += "<br>Verbundene Controller (Fabrics): " + std::to_string(fabrics);
    result += "<br>Geräte: " + std::to_string(exportedCount());
    if (_notExported > 0)
        result += "<br><b>Nicht exportiert (Limit " + std::to_string(MAX_BRIDGED_DEVICE_COUNT) + "): " + std::to_string(_notExported) + "</b>";
    result += "<br>Manueller Kopplungscode: <b>";
    result += Matter.getManualPairingCode().c_str();
    result += "</b></p>";
}

#endif

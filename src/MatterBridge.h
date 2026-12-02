#pragma once
#include <functional>
#if !defined(SMARTHOMEBRIDGE_DEVICESONLY) && defined(OPENBUS_MATTER)

#include "SmartHomeBridgeModule.h"
#include "DynamicPointerArray.h"

#include <Matter.h>
#include <esp_matter.h>
#include <esp_matter_bridge.h>

class MatterBridge;

// Base of the Matter device classes (Switch/MatterSwitch, Dimmer/MatterDimmer, ...).
// Not a wrapper of the SDK: the device classes call the esp-matter API directly. This class holds only the
// glue to the bridge: bridged endpoint, routing of the attribute callbacks (MatterEndPoint of the Arduino
// Matter library), echo suppression and the hand-over between the CHIP task and the OpenBUS loop.
//
// Threads:
//  - attributeChangeCB / matterAttributeChanged: CHIP task. Only marks the device (markChanged()), sends nothing.
//  - processPending: OpenBUS loop, after the Matter state did not change for settleTimeMs(). Reads the settled
//    attributes and sends one KNX command. Commands like LevelControl "On" change the attributes in several steps
//    and timer ticks, the settle time combines them.
//  - setPower / setBrightness ... (KNX -> Matter): OpenBUS loop, updateAttribute() never blocks: when the CHIP stack
//    is busy (e.g. PASE/CASE crypto), pushState() is retried from the loop.
class MatterBridgedDevice : public MatterEndPoint
{
    friend class MatterBridge;
    esp_matter_bridge::device_t* _device = nullptr;
    // true while this device writes an attribute itself (KNX -> Matter): the PRE_UPDATE callback of this write
    // must not be sent back to KNX. Only changed with the CHIP stack lock held.
    bool _updating = false;
    volatile bool _pending = false;      // set in the CHIP task, cleared in the loop
    volatile uint32_t _changedAt = 0;    // millis() of the last change from Matter
    bool _syncPending = false;           // loop only: KNX -> Matter update not done, CHIP stack was busy
protected:
    MatterBridge* _bridge;
    uint8_t _channelIndex;

    MatterBridgedDevice(MatterBridge* bridge, uint8_t channelIndex);
    // Registers the device at the bridge, the endpoint is created when the Matter stack runs.
    // Call in setup() of the device class.
    void registerAtBridge();
    // Matter device type id of the endpoint (e.g. on_off_light::get_device_type_id())
    virtual uint32_t matterDeviceTypeId() = 0;
    // Adds the clusters of the device type to the endpoint (e.g. on_off_light::add())
    virtual esp_err_t addDeviceType(esp_matter::endpoint_t* endpoint) = 0;
    // KNX -> Matter: writes an attribute, the callback caused by it is ignored.
    // Returns false (and schedules pushState()) when the CHIP stack is busy.
    bool updateAttribute(uint32_t clusterId, uint32_t attributeId, esp_matter_attr_val_t value);
    // KNX -> Matter for code-driven clusters of connectedhomeip (e.g. BooleanState, AirQuality), whose state is not
    // the esp-matter attribute storage: runs `update` with the CHIP stack lock. Returns false (and schedules
    // pushState()) when the CHIP stack is busy.
    bool updateServer(const std::function<void()>& update);
    // Loop: reads an attribute, false when the CHIP stack is busy (then processPending is repeated)
    bool readAttribute(uint32_t clusterId, uint32_t attributeId, esp_matter_attr_val_t& value);
    // KNX -> Matter: write the last KNX state again (after updateAttribute failed)
    virtual void pushState() = 0;
    // Matter -> KNX, OpenBUS loop: send the settled Matter state to the channel. Return false to retry later.
    virtual bool processPending() = 0;
    // CHIP task: marks the device for processPending() (Matter commands that are not attribute changes, e.g. Lock)
    void markPending();
    // Variant of the device type that changes clusters or features (e.g. alarm sub type, thermostat heating /
    // cooling). With ParamBRI_CHDeviceType it forms the configuration signature: a changed signature gives the
    // channel a new endpoint, so the controllers do not keep a cached, outdated structure.
    virtual uint8_t matterVariant() { return 0; }
    // Time without Matter changes before processPending() runs
    virtual uint32_t settleTimeMs() { return 0; }
    // Marks persistent attributes that change often (KNX status) for deferred NVS writes
    static void deferPersistence(esp_matter::endpoint_t* endpoint, uint32_t clusterId, uint32_t attributeId);
    // MatterEndPoint, CHIP task: PRE_UPDATE of an attribute of this endpoint
    bool attributeChangeCB(uint16_t endpoint_id, uint32_t cluster_id, uint32_t attribute_id, esp_matter_attr_val_t* val) override;
    // CHIP task: true when the attribute is relevant for KNX (the device is then marked)
    virtual bool isKnxAttribute(uint32_t clusterId, uint32_t attributeId) = 0;
public:
    // Deleting a device removes its endpoint permanently (the controllers lose the device with rooms and
    // automations). Only for channels that are removed from the configuration.
    virtual ~MatterBridgedDevice() {}
    uint8_t channelIndex() { return _channelIndex; }
    bool isExported() { return _device != nullptr; }
    virtual const char* matterTypeName() = 0;
};

class MatterBridge : public BridgeBase
{
    SmartHomeBridgeModule* _module = nullptr;
    esp_matter::node_t* _node = nullptr;
    uint16_t _aggregatorEndpointId = 0;
    bool _started = false;
    uint16_t _notExported = 0;
    volatile bool _processingRequested = false;
    DynamicPointerArray<MatterBridgedDevice> _devices;
    static esp_err_t deviceTypeCallback(esp_matter::endpoint_t* endpoint, uint32_t deviceTypeId, void* privData);
    esp_matter_bridge::device_t* resumeEndpoint(MatterBridgedDevice* device);
    esp_matter_bridge::device_t* createEndpoint(MatterBridgedDevice* device);
    uint16_t configSignature(MatterBridgedDevice* device);
    void completeEndpoint(MatterBridgedDevice* device);
    void removeStaleEndpoints();
    void loadOrCreateSetupData(uint32_t& passcode, uint16_t& discriminator);
    uint16_t exportedCount();
    uint8_t fabricCount();
    void printStatus();
    void printEndpoints();
    void printMemory();
    void factoryReset();
    // Commissioning window ("Pairing"): open as long as the KNX programming mode is on (PROG button, ETS, console);
    // the web page and "mt open" open it for PAIRING_WINDOW_S without the programming mode. Without a fabric the
    // stack opens it itself after the start.
    bool _progMode = false;
    uint32_t _pairingCheckAt = 0;
    bool isPairingOpen();
    void openPairing(uint16_t seconds);
    void closePairing();
    void togglePairing();
    std::string pairingQrSvg();
public:
    SwitchBridge* createSwitch(KnxChannelSwitch& channel, uint8_t _channelIndex /* this parameter is used in macros, do not rename */, uint8_t deviceType) override;
    DimmerBridge* createDimmer(KnxChannelDimmer& channel, uint8_t _channelIndex /* this parameter is used in macros, do not rename */, uint8_t deviceType) override;
    RGBBridge* createRGB(KnxChannelRGB& channel, uint8_t _channelIndex /* this parameter is used in macros, do not rename */, uint8_t deviceType) override;
    RolladenBridge* createJalousien(KnxChannelJalousie& channel, uint8_t _channelIndex /* this parameter is used in macros, do not rename */, uint8_t deviceType) override;
    RolladenBridge* createRolladen(KnxChannelRolladen& channel, uint8_t _channelIndex /* this parameter is used in macros, do not rename */, uint8_t deviceType) override;
    DoorWindowBridge* createDoorWindow(KnxChannelDoorWindow& channel, uint8_t _channelIndex /* this parameter is used in macros, do not rename */, uint8_t deviceType) override;
    DeviceBridge* createDisplay(KnxChannelDisplay& channel, uint8_t _channelIndex /* this parameter is used in macros, do not rename */, uint8_t deviceType) override;
    AlarmBridge* createSensor(KnxChannelAlarm& channel, uint8_t _channelIndex /* this parameter is used in macros, do not rename */, uint8_t deviceType) override;
    ThermostatBridge* createThermostat(KnxChannelThermostat& channel, uint8_t _channelIndex /* this parameter is used in macros, do not rename */, uint8_t deviceType) override;
    FanBridge* createFan(KnxChannelFan& channel, uint8_t _channelIndex /* this parameter is used in macros, do not rename */, uint8_t deviceType) override;
    LockBridge* createLock(KnxChannelLock& channel, uint8_t _channelIndex /* this parameter is used in macros, do not rename */, uint8_t deviceType) override;
    SceneBridge* createScene(KnxChannelScene& channel, uint8_t _channelIndex /* this parameter is used in macros, do not rename */, uint8_t deviceType) override;

    const std::string name() override;
    void initialize(SmartHomeBridgeModule* module) override;
    void registerWebPages() override;
    void start(SmartHomeBridgeModule* module) override;
    void loop() override;
    bool processCommand(const std::string cmd, bool diagnoseKo) override;
    void showHelp() override;
    void getInformation(std::string& result) override;

    // for MatterBridgedDevice
    void registerDevice(MatterBridgedDevice* device);
    void unregisterDevice(MatterBridgedDevice* device);
    void requestProcessing();
};

#endif

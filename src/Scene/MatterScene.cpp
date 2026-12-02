#if !defined(SMARTHOMEBRIDGE_DEVICESONLY) && defined(OPENBUS_MATTER)

#include "MatterScene.h"

using namespace esp_matter;
using namespace chip::app::Clusters;

MatterScene::MatterScene(MatterBridge* bridge, uint8_t channelIndex)
    : MatterBridgedDevice(bridge, channelIndex)
{
}

MatterScene::~MatterScene()
{
    _bridge->unregisterDevice(this);
}

void MatterScene::setup(uint8_t _channelIndex)
{
    registerAtBridge();
}

const char* MatterScene::matterTypeName()
{
    return "On/Off Plug-in Unit (Scene)";
}

uint32_t MatterScene::matterDeviceTypeId()
{
    return endpoint::on_off_plug_in_unit::get_device_type_id();
}

esp_err_t MatterScene::addDeviceType(endpoint_t* ep)
{
    endpoint::on_off_plug_in_unit::config_t config;
    config.on_off.on_off = false;
    config.on_off_lighting.start_up_on_off = nullptr;
    esp_err_t err = endpoint::on_off_plug_in_unit::add(ep, &config);
    if (err == ESP_OK)
        deferPersistence(ep, OnOff::Id, OnOff::Attributes::OnOff::Id);
    return err;
}

// KNX -> Matter (OpenBUS loop)
void MatterScene::setActivating(bool activating)
{
    _activating = activating;
    updateAttribute(OnOff::Id, OnOff::Attributes::OnOff::Id, esp_matter_bool(activating));
}

void MatterScene::pushState()
{
    setActivating(_activating);
}

// CHIP task
bool MatterScene::isKnxAttribute(uint32_t clusterId, uint32_t attributeId)
{
    return clusterId == OnOff::Id && attributeId == OnOff::Attributes::OnOff::Id;
}

// Matter -> KNX (OpenBUS loop)
bool MatterScene::processPending()
{
    esp_matter_attr_val_t val = esp_matter_invalid(nullptr);
    if (!readAttribute(OnOff::Id, OnOff::Attributes::OnOff::Id, val))
        return false;
    if (val.val.b && !_activating)
    {
        // the channel does not report the activation to the calling bridge: OnOff stays on until the channel
        // reports the end (setActivating(false))
        _activating = true;
        _channel->commandActivate(this);
    }
    else if (!val.val.b && _activating)
        updateAttribute(OnOff::Id, OnOff::Attributes::OnOff::Id, esp_matter_bool(true)); // runs until the channel ends it
    return true;
}

#endif

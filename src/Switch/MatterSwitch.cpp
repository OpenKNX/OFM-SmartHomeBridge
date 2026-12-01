#if !defined(SMARTHOMEBRIDGE_DEVICESONLY) && defined(OPENBUS_MATTER)

#include "MatterSwitch.h"
#include "knxprod.h"

using namespace esp_matter;
using namespace chip::app::Clusters;

MatterSwitch::MatterSwitch(MatterBridge* bridge, uint8_t channelIndex)
    : MatterBridgedDevice(bridge, channelIndex)
{
}

MatterSwitch::~MatterSwitch()
{
    _bridge->unregisterDevice(this);
}

void MatterSwitch::setup(uint8_t _channelIndex)
{
    // device type 20 is a light (KnxChannelSwitch is used for light type 0), 10 and 11 are switch and socket
    _light = ParamBRI_CHDeviceType == 20;
    registerAtBridge();
}

const char* MatterSwitch::matterTypeName()
{
    return _light ? "On/Off Light" : "On/Off Plug-in Unit";
}

uint32_t MatterSwitch::matterDeviceTypeId()
{
    return _light ? endpoint::on_off_light::get_device_type_id() : endpoint::on_off_plug_in_unit::get_device_type_id();
}

esp_err_t MatterSwitch::addDeviceType(endpoint_t* ep)
{
    esp_err_t err;
    if (_light)
    {
        endpoint::on_off_light::config_t config;
        config.on_off.on_off = _power;
        config.on_off_lighting.start_up_on_off = nullptr; // KNX decides the state after a restart
        err = endpoint::on_off_light::add(ep, &config);
    }
    else
    {
        endpoint::on_off_plug_in_unit::config_t config;
        config.on_off.on_off = _power;
        config.on_off_lighting.start_up_on_off = nullptr;
        err = endpoint::on_off_plug_in_unit::add(ep, &config);
    }
    if (err == ESP_OK)
        deferPersistence(ep, OnOff::Id, OnOff::Attributes::OnOff::Id); // KNX status: no flash write per telegram
    return err;
}

// KNX -> Matter (OpenBUS loop)
void MatterSwitch::setPower(bool on)
{
    _power = on;
    updateAttribute(OnOff::Id, OnOff::Attributes::OnOff::Id, esp_matter_bool(on));
}

void MatterSwitch::pushState()
{
    setPower(_power);
}

// CHIP task
bool MatterSwitch::isKnxAttribute(uint32_t clusterId, uint32_t attributeId)
{
    return clusterId == OnOff::Id && attributeId == OnOff::Attributes::OnOff::Id;
}

// Matter -> KNX (OpenBUS loop), settled state
bool MatterSwitch::processPending()
{
    esp_matter_attr_val_t val = esp_matter_invalid(nullptr);
    if (!readAttribute(OnOff::Id, OnOff::Attributes::OnOff::Id, val))
        return false;
    if (val.val.b == _power)
        return true; // e.g. toggled twice
    _power = val.val.b;
    _channel->commandPower(this, _power);
    return true;
}

#endif

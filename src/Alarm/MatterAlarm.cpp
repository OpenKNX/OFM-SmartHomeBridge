#if !defined(SMARTHOMEBRIDGE_DEVICESONLY) && defined(OPENBUS_MATTER)

#include "MatterAlarm.h"
#include <app/clusters/air-quality-server/air-quality-server.h>
#include <app/clusters/boolean-state-server/boolean-state-cluster.h>
#include <data_model_provider/esp_matter_data_model_provider.h>

using namespace esp_matter;
using namespace chip::app::Clusters;

MatterAlarm::MatterAlarm(MatterBridge* bridge, uint8_t channelIndex, AlarmType type)
    : MatterBridgedDevice(bridge, channelIndex), _type(type)
{
}

MatterAlarm::~MatterAlarm()
{
    _bridge->unregisterDevice(this);
    if (_airQuality != nullptr)
    {
        lock::ScopedChipStackLock lock(portMAX_DELAY);
        delete _airQuality; // unregisters its attribute access
        _airQuality = nullptr;
    }
}

void MatterAlarm::setup(uint8_t _channelIndex)
{
    registerAtBridge();
}

const char* MatterAlarm::matterTypeName()
{
    switch (_type)
    {
    case AlarmTypeContact: return "Contact Sensor";
    case AlarmTypeMotion: return "Occupancy Sensor (Motion)";
    case AlarmTypeOccupancy: return "Occupancy Sensor";
    case AlarmTypeLeak: return "Water Leak Detector";
    case AlarmTypeSmoke: return "Smoke CO Alarm (Smoke)";
    case AlarmTypeCarbonMonoxid: return "Smoke CO Alarm (CO)";
    case AlarmTypeCarbonDioxid: return "Air Quality Sensor (CO2)";
    }
    return "Contact Sensor";
}

uint32_t MatterAlarm::matterDeviceTypeId()
{
    switch (_type)
    {
    case AlarmTypeMotion:
    case AlarmTypeOccupancy: return endpoint::occupancy_sensor::get_device_type_id();
    case AlarmTypeLeak: return endpoint::water_leak_detector::get_device_type_id();
    case AlarmTypeSmoke:
    case AlarmTypeCarbonMonoxid: return endpoint::smoke_co_alarm::get_device_type_id();
    case AlarmTypeCarbonDioxid: return endpoint::air_quality_sensor::get_device_type_id();
    default: return endpoint::contact_sensor::get_device_type_id();
    }
}

esp_err_t MatterAlarm::addDeviceType(endpoint_t* ep)
{
    // the state is set by pushState() after the endpoint is enabled
    switch (_type)
    {
    case AlarmTypeMotion:
    case AlarmTypeOccupancy:
    {
        endpoint::occupancy_sensor::config_t config;
        bool motion = _type == AlarmTypeMotion;
        config.occupancy_sensing.feature_flags = motion ? cluster::occupancy_sensing::feature::passive_infrared::get_id()
                                                        : cluster::occupancy_sensing::feature::other::get_id();
        // OccupancySensorType(Bitmap) are deprecated, PIR is the value controllers know best
        config.occupancy_sensing.occupancy_sensor_type = 0;
        config.occupancy_sensing.occupancy_sensor_type_bitmap = 0x01;
        return endpoint::occupancy_sensor::add(ep, &config);
    }
    case AlarmTypeLeak:
    {
        endpoint::water_leak_detector::config_t config;
        return endpoint::water_leak_detector::add(ep, &config);
    }
    case AlarmTypeSmoke:
    case AlarmTypeCarbonMonoxid:
    {
        endpoint::smoke_co_alarm::config_t config;
        config.smoke_co_alarm.feature_flags = _type == AlarmTypeSmoke ? cluster::smoke_co_alarm::feature::smoke_alarm::get_id()
                                                                      : cluster::smoke_co_alarm::feature::co_alarm::get_id();
        return endpoint::smoke_co_alarm::add(ep, &config);
    }
    case AlarmTypeCarbonDioxid:
    {
        endpoint::air_quality_sensor::config_t config;
        return endpoint::air_quality_sensor::add(ep, &config);
    }
    default:
    {
        endpoint::contact_sensor::config_t config;
        config.boolean_state.state_value = true; // closed
        return endpoint::contact_sensor::add(ep, &config);
    }
    }
}

// KNX -> Matter (OpenBUS loop)
void MatterAlarm::setDetected(bool detected)
{
    _detected = detected;
    switch (_type)
    {
    case AlarmTypeMotion:
    case AlarmTypeOccupancy:
        updateAttribute(OccupancySensing::Id, OccupancySensing::Attributes::Occupancy::Id, esp_matter_bitmap8(detected ? 0x01 : 0x00));
        break;
    case AlarmTypeLeak:
        updateBooleanState(detected);
        break;
    case AlarmTypeSmoke:
        updateAttribute(SmokeCoAlarm::Id, SmokeCoAlarm::Attributes::SmokeState::Id,
                        esp_matter_enum8(detected ? (uint8_t)SmokeCoAlarm::AlarmStateEnum::kCritical : (uint8_t)SmokeCoAlarm::AlarmStateEnum::kNormal));
        updateAttribute(SmokeCoAlarm::Id, SmokeCoAlarm::Attributes::ExpressedState::Id,
                        esp_matter_enum8(detected ? (uint8_t)SmokeCoAlarm::ExpressedStateEnum::kSmokeAlarm : (uint8_t)SmokeCoAlarm::ExpressedStateEnum::kNormal));
        break;
    case AlarmTypeCarbonMonoxid:
        updateAttribute(SmokeCoAlarm::Id, SmokeCoAlarm::Attributes::COState::Id,
                        esp_matter_enum8(detected ? (uint8_t)SmokeCoAlarm::AlarmStateEnum::kCritical : (uint8_t)SmokeCoAlarm::AlarmStateEnum::kNormal));
        updateAttribute(SmokeCoAlarm::Id, SmokeCoAlarm::Attributes::ExpressedState::Id,
                        esp_matter_enum8(detected ? (uint8_t)SmokeCoAlarm::ExpressedStateEnum::kCOAlarm : (uint8_t)SmokeCoAlarm::ExpressedStateEnum::kNormal));
        break;
    case AlarmTypeCarbonDioxid:
        updateAirQuality(detected);
        break;
    default:
        updateBooleanState(!detected); // contact: true = closed
        break;
    }
}

void MatterAlarm::updateBooleanState(bool value)
{
    // the attribute storage is not used by the code-driven cluster (an update fails there)
    uint16_t endpointId = getEndPointId();
    updateServer([endpointId, value]() {
        // the cluster object esp-matter registered for the endpoint (data_model_provider/clusters/boolean_state_integration.cpp)
        auto* server = esp_matter::data_model::provider::get_instance().registry().Get(chip::app::ConcreteClusterPath(endpointId, BooleanState::Id));
        if (server != nullptr)
            static_cast<BooleanStateCluster*>(server)->SetStateValue(value); // reports the attribute and the StateChange event
    });
}

void MatterAlarm::updateAirQuality(bool poor)
{
    uint16_t endpointId = getEndPointId();
    updateServer([this, endpointId, poor]() {
        if (_airQuality == nullptr)
        {
            // Init() needs the enabled endpoint (it checks the server cluster in the ember tables)
            _airQuality = new AirQuality::Instance(endpointId, chip::BitMask<AirQuality::Feature>(0));
            if (_airQuality->Init() != CHIP_NO_ERROR)
            {
                delete _airQuality;
                _airQuality = nullptr;
                return;
            }
        }
        _airQuality->UpdateAirQuality(poor ? AirQuality::AirQualityEnum::kPoor : AirQuality::AirQualityEnum::kGood);
    });
}

void MatterAlarm::pushState()
{
    setDetected(_detected);
}

#endif

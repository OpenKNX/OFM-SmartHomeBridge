#if !defined(SMARTHOMEBRIDGE_DEVICESONLY) && !defined(OPENBUS_MATTER)

#include "HomeKitSdk.h"
#include "OpenBUS.h"

namespace HomeKit
{
    Accessory* Accessory::_current = nullptr;
    ServiceBase* ServiceBase::_current = nullptr;

    // first instance id for the characteristics the SDK adds itself (Manufacturer, Model, ...),
    // far above the ids of the HomeSpan numbering
    static const int32_t SdkInternalIidBase = 101;

    static char* persistentString(const std::string& value)
    {
        char* result = (char*)HS_MALLOC(value.length() + 1);
        if (result != nullptr)
            memcpy(result, value.c_str(), value.length() + 1);
        return result;
    }

    static int identifyRoutine(hap_acc_t*)
    {
        return HAP_SUCCESS;
    }

    Accessory::Accessory(int32_t aid, const char* name, hap_cid_t category)
    {
        static char* manufacturer = persistentString("OpenBUS");
        static char* model = persistentString("SmartHomeBridge");
        static char* firmware = persistentString(openbus.info.humanFirmwareVersion());
        static char* serialNumber = persistentString(openbus.info.humanSerialNumber());

        hap_acc_cfg_t cfg = {};
        cfg.name = (char*)name;
        cfg.manufacturer = manufacturer;
        cfg.model = model;
        cfg.serial_num = serialNumber;
        cfg.fw_rev = firmware;
        cfg.hw_rev = nullptr;
        cfg.pv = (char*)"1.1.0";
        cfg.cid = category;
        cfg.identify_routine = identifyRoutine;

        _ha = hap_acc_create(&cfg);
        if (_ha == nullptr)
        {
            logError("HomeKit", "Accessory %d could not be created", (int)aid);
            return;
        }

        // HomeSpan numbering: AccessoryInformation = 1, Identify = 2, Name = 3, own services from 4
        int32_t internalIid = SdkInternalIidBase;
        for (hap_serv_t* hs = hap_acc_get_first_serv(_ha); hs != nullptr; hs = hap_serv_get_next(hs))
        {
            bool information = strcmp(hap_serv_get_type_uuid(hs), HAP_SERV_UUID_ACCESSORY_INFORMATION) == 0;
            hap_serv_set_iid(hs, information ? 1 : internalIid++);
            for (hap_char_t* hc = hap_serv_get_first_char(hs); hc != nullptr; hc = hap_char_get_next(hc))
            {
                const char* uuid = hap_char_get_type_uuid(hc);
                if (information && strcmp(uuid, HAP_CHAR_UUID_IDENTIFY) == 0)
                    hap_char_set_iid(hc, 2);
                else if (information && strcmp(uuid, HAP_CHAR_UUID_NAME) == 0)
                    hap_char_set_iid(hc, 3);
                else
                    hap_char_set_iid(hc, internalIid++);
            }
        }
        _nextIid = 4;

        if (aid == 1)
            hap_add_accessory(_ha);
        else
            hap_add_bridged_accessory(_ha, aid);

        _current = this;
        ServiceBase::_current = nullptr;
    }

    ServiceBase::ServiceBase(const char* uuid)
    {
        _current = nullptr;
        auto accessory = Accessory::_current;
        if (accessory == nullptr || accessory->_ha == nullptr)
        {
            logError("HomeKit", "Service %s without accessory", uuid);
            return;
        }
        _hs = hap_serv_create((char*)uuid);
        if (_hs == nullptr)
        {
            logError("HomeKit", "Service %s could not be created", uuid);
            return;
        }
        hap_serv_set_priv(_hs, this);
        hap_serv_set_write_cb(_hs, writeCallback);
        hap_acc_add_serv(accessory->_ha, _hs);
        hap_serv_set_iid(_hs, accessory->_nextIid++);
        _current = this;
    }

    CharacteristicBase* ServiceBase::find(hap_char_t* hc)
    {
        for (auto characteristic = _firstCharacteristic; characteristic != nullptr; characteristic = characteristic->_next)
        {
            if (characteristic->_hc == hc)
                return characteristic;
        }
        return nullptr;
    }

    int ServiceBase::writeCallback(hap_write_data_t writeData[], int count, void* servicePriv, void*)
    {
        auto service = (ServiceBase*)servicePriv;
        if (service == nullptr)
            return HAP_FAIL;

        // Same sequence as HomeSpan: mark the written characteristics, call update(), take over the values when accepted
        for (int i = 0; i < count; i++)
        {
            auto characteristic = service->find(writeData[i].hc);
            if (characteristic != nullptr)
            {
                characteristic->_newVal = writeData[i].val;
                characteristic->_updated = true;
            }
        }

        bool accepted = service->update();

        for (int i = 0; i < count; i++)
        {
            auto characteristic = service->find(writeData[i].hc);
            if (characteristic == nullptr)
            {
                *(writeData[i].status) = HAP_STATUS_RES_ABSENT;
                continue;
            }
            characteristic->_updated = false;
            if (accepted)
            {
                hap_char_update_val(writeData[i].hc, &(writeData[i].val));
                *(writeData[i].status) = HAP_STATUS_SUCCESS;
            }
            else
                *(writeData[i].status) = HAP_STATUS_COMM_ERR;
        }
        return accepted ? HAP_SUCCESS : HAP_FAIL;
    }

    CharacteristicBase::CharacteristicBase(hap_char_t* hc, float min, float max)
        : _hc(hc), _minValue(min), _maxValue(max)
    {
        auto service = ServiceBase::_current;
        auto accessory = Accessory::_current;
        if (_hc == nullptr)
        {
            logError("HomeKit", "Characteristic could not be created");
            return;
        }
        if (service == nullptr || service->_hs == nullptr || accessory == nullptr)
        {
            logError("HomeKit", "Characteristic %s without service", hap_char_get_type_uuid(_hc));
            return;
        }
        hap_serv_add_char(service->_hs, _hc);
        hap_char_set_iid(_hc, accessory->_nextIid++);

        if (service->_firstCharacteristic == nullptr)
            service->_firstCharacteristic = this;
        else
        {
            auto last = service->_firstCharacteristic;
            while (last->_next != nullptr)
                last = last->_next;
            last->_next = this;
        }
    }

    double CharacteristicBase::toDouble(const hap_val_t& value) const
    {
        if (_hc == nullptr)
            return 0;
        switch (hap_char_get_format(_hc))
        {
            case HAP_CHAR_FORMAT_BOOL:
                return value.b ? 1 : 0;
            case HAP_CHAR_FORMAT_UINT8:
            case HAP_CHAR_FORMAT_UINT16:
            case HAP_CHAR_FORMAT_UINT32:
                return value.u;
            case HAP_CHAR_FORMAT_UINT64:
                return value.i64;
            case HAP_CHAR_FORMAT_INT:
                return value.i;
            case HAP_CHAR_FORMAT_FLOAT:
                return value.f;
            default:
                return 0;
        }
    }

    void CharacteristicBase::setValue(double value)
    {
        if (_hc == nullptr)
            return;
        if (value < _minValue)
            value = _minValue;
        if (value > _maxValue)
            value = _maxValue;

        hap_val_t newValue = {};
        switch (hap_char_get_format(_hc))
        {
            case HAP_CHAR_FORMAT_BOOL:
                newValue.b = value != 0;
                break;
            case HAP_CHAR_FORMAT_UINT8:
            case HAP_CHAR_FORMAT_UINT16:
            case HAP_CHAR_FORMAT_UINT32:
                newValue.u = (uint32_t)value;
                break;
            case HAP_CHAR_FORMAT_UINT64:
                newValue.i64 = (uint64_t)value;
                break;
            case HAP_CHAR_FORMAT_INT:
                newValue.i = (int)value;
                break;
            case HAP_CHAR_FORMAT_FLOAT:
                newValue.f = (float)value;
                break;
            default:
                return;
        }
        if (hap_char_update_val(_hc, &newValue) != HAP_SUCCESS)
            logError("HomeKit", "Value %f for characteristic %s not accepted", value, hap_char_get_type_uuid(_hc));
    }

    void CharacteristicBase::setRange(float min, float max, float step)
    {
        if (_hc == nullptr)
            return;
        _minValue = min;
        _maxValue = max;
        if (hap_char_get_format(_hc) == HAP_CHAR_FORMAT_FLOAT)
            hap_char_float_set_constraints(_hc, min, max, step);
        else
            hap_char_int_set_constraints(_hc, (int)min, (int)max, (int)step);
    }

    namespace Characteristic
    {
        CurrentTemperature::CurrentTemperature(float value)
            : CharacteristicBase(hap_char_current_temperature_create(value), -270, 100)
        {
            if (handle() != nullptr)
                hap_char_float_set_constraints(handle(), -270, 100, 0.1);
        }
    } // namespace Characteristic
} // namespace HomeKit

#endif

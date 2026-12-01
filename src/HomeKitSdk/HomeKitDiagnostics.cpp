#if !defined(SMARTHOMEBRIDGE_DEVICESONLY) && !defined(OPENBUS_MATTER)

#include "HomeKitDiagnostics.h"
#include "OpenBUS.h"
#include <hap_apple_servs.h>

// Measurement of the GET /characteristics requests of the controllers: the SDK reads the query with
// httpd_req_get_url_query_len(), the call is wrapped by the linker (-Wl,--wrap, scripts/esp_homekit_sdk.py)
extern "C" size_t __real_httpd_req_get_url_query_len(httpd_req_t* r);
extern "C" size_t __wrap_httpd_req_get_url_query_len(httpd_req_t* r);

namespace HomeKit
{
    namespace Diagnostics
    {
        static httpd_handle_t _server = nullptr;
        static TaskHandle_t _task = nullptr;
        static DebugLevel _debugLevel = DebugLevel::Off;

        // written in the HAP httpd task only
        static volatile uint32_t _uriTooLong = 0;
        static volatile uint32_t _headerTooLarge = 0;
        static volatile uint32_t _badRequest = 0;
        static volatile uint32_t _serverError = 0;
        static volatile int32_t _sessions = 0;
        static volatile uint32_t _connects = 0;
        static volatile uint32_t _disconnects = 0;
        static volatile uint32_t _characteristicReads = 0;
        static volatile uint32_t _maxUriLength = 0;
        static volatile uint32_t _maxUriIds = 0;
        static volatile uint32_t _lastUriLength = 0;

        // Prefix and the longest optional parameters of a read request (HAP spec)
        static const uint32_t ReadUriPrefixLength = 20;      // "/characteristics?id="
        static const uint32_t ReadUriParametersLength = 27;  // "&meta=1&perms=1&type=1&ev=1"
        static const uint32_t TargetDevices = 99;

        static void measureRequest(httpd_req_t* req)
        {
            if (_server == nullptr || req == nullptr || req->handle != _server)
                return;
            const char* uri = req->uri;
            if (strncmp(uri, "/characteristics", 16) != 0)
                return;
            uint32_t length = strlen(uri);
            uint32_t ids = 0;
            const char* idStart = strstr(uri, "id=");
            if (idStart != nullptr)
            {
                ids = 1;
                for (const char* p = idStart + 3; *p != 0 && *p != '&'; p++)
                    if (*p == ',')
                        ids++;
            }
            _characteristicReads = _characteristicReads + 1;
            _lastUriLength = length;
            if (length > _maxUriLength)
            {
                _maxUriLength = length;
                _maxUriIds = ids;
                if (_debugLevel != DebugLevel::Off)
                    logInfo("HomeKit", "Longest read request so far: %u characters, %u characteristics", (unsigned)length, (unsigned)ids);
            }
        }

        struct UriEstimate
        {
            uint32_t devices = 0;
            uint32_t characteristics = 0;
            uint32_t length = 0;          // all readable characteristics of all devices in one request
            uint32_t largestDevice = 0;   // id list length of the device with the most characteristics
        };

        static uint32_t digits(uint32_t value)
        {
            uint32_t count = 1;
            while (value >= 10)
            {
                value /= 10;
                count++;
            }
            return count;
        }

        // Longest read request the Home app can send for the current database: every readable characteristic of
        // the devices (without AccessoryInformation / ProtocolInformation, which the app reads on setup only)
        static UriEstimate estimateUri()
        {
            UriEstimate estimate;
            uint32_t idsLength = 0;
            for (hap_acc_t* ha = hap_get_first_acc(); ha != nullptr; ha = hap_acc_get_next(ha))
            {
                uint32_t aid = hap_acc_get_aid(ha);
                if (aid == 1)
                    continue;
                estimate.devices++;
                uint32_t deviceLength = 0;
                for (hap_serv_t* hs = hap_acc_get_first_serv(ha); hs != nullptr; hs = hap_serv_get_next(hs))
                {
                    const char* uuid = hap_serv_get_type_uuid(hs);
                    if (strcmp(uuid, HAP_SERV_UUID_ACCESSORY_INFORMATION) == 0 || strcmp(uuid, HAP_SERV_UUID_PROTOCOL_INFORMATION) == 0)
                        continue;
                    for (hap_char_t* hc = hap_serv_get_first_char(hs); hc != nullptr; hc = hap_char_get_next(hc))
                    {
                        if ((hap_char_get_perm(hc) & HAP_CHAR_PERM_PR) == 0)
                            continue;
                        estimate.characteristics++;
                        deviceLength += digits(aid) + 1 + digits(hap_char_get_iid(hc)) + 1; // "aid.iid,"
                    }
                }
                idsLength += deviceLength;
                if (deviceLength > estimate.largestDevice)
                    estimate.largestDevice = deviceLength;
            }
            estimate.length = ReadUriPrefixLength + (idsLength > 0 ? idsLength - 1 : 0) + ReadUriParametersLength;
            return estimate;
        }

        // Length for TargetDevices devices: with the average device of the current database and if all devices
        // were like the largest one (ids of devices 2..TargetDevices+1, the aid of the largest device has 1-3 digits)
        static void extrapolate(const UriEstimate& estimate, uint32_t& average, uint32_t& largest)
        {
            average = largest = 0;
            if (estimate.devices == 0)
                return;
            uint32_t ids = estimate.length - ReadUriPrefixLength - ReadUriParametersLength + 1;
            // ids of the current devices without the aid digits, plus the aid digits of the target count
            uint32_t aidDigitsTarget = 0;
            for (uint32_t aid = 2; aid < TargetDevices + 2; aid++)
                aidDigitsTarget += digits(aid);
            uint32_t aidDigitsCurrent = 0;
            for (hap_acc_t* ha = hap_get_first_acc(); ha != nullptr; ha = hap_acc_get_next(ha))
                if (hap_acc_get_aid(ha) != 1)
                    aidDigitsCurrent += digits(hap_acc_get_aid(ha));
            double perDevice = (double)ids / estimate.devices;
            double aidPerDevice = (double)aidDigitsCurrent / estimate.devices;
            double charsPerDevice = (double)estimate.characteristics / estimate.devices;
            // every characteristic id contains the aid once
            double withoutAid = perDevice - aidPerDevice * charsPerDevice;
            average = ReadUriPrefixLength + ReadUriParametersLength - 1 +
                      (uint32_t)(withoutAid * TargetDevices + charsPerDevice * aidDigitsTarget + 0.5);
            largest = ReadUriPrefixLength + ReadUriParametersLength - 1 + estimate.largestDevice * TargetDevices +
                      (uint32_t)(TargetDevices * 2); // up to 3 aid digits instead of 1 per id, rough upper bound
        }

        void measure(httpd_req_t* req)
        {
            measureRequest(req);
        }

        static void captureTask(void*)
        {
            _task = xTaskGetCurrentTaskHandle();
        }

        static esp_err_t errorHandler(httpd_req_t* req, httpd_err_code_t error)
        {
            int socket = httpd_req_to_sockfd(req);
            switch (error)
            {
                case HTTPD_414_URI_TOO_LONG:
                    _uriTooLong = _uriTooLong + 1;
                    logError("HomeKit", "Request rejected: URI longer than %d characters (socket %d, total %u)", CONFIG_HTTPD_MAX_URI_LEN, socket, (unsigned)_uriTooLong);
                    break;
                case HTTPD_431_REQ_HDR_FIELDS_TOO_LARGE:
                    _headerTooLarge = _headerTooLarge + 1;
                    logError("HomeKit", "Request rejected: header longer than %d characters (socket %d, total %u)", CONFIG_HTTPD_MAX_REQ_HDR_LEN, socket, (unsigned)_headerTooLarge);
                    break;
                case HTTPD_400_BAD_REQUEST:
                    _badRequest = _badRequest + 1;
                    logError("HomeKit", "Request rejected: bad request (socket %d, total %u)", socket, (unsigned)_badRequest);
                    break;
                default:
                    _serverError = _serverError + 1;
                    logError("HomeKit", "Request rejected: HTTP error %d (socket %d, total %u)", (int)error, socket, (unsigned)_serverError);
                    break;
            }
            // same as the default handling of esp_http_server: send the error and close the connection
            httpd_resp_send_err(req, error, nullptr);
            return ESP_FAIL;
        }

        void start(httpd_handle_t server)
        {
            _server = server;
            if (_server == nullptr)
                return;
            httpd_register_err_handler(_server, HTTPD_400_BAD_REQUEST, errorHandler);
            httpd_register_err_handler(_server, HTTPD_414_URI_TOO_LONG, errorHandler);
            httpd_register_err_handler(_server, HTTPD_431_REQ_HDR_FIELDS_TOO_LARGE, errorHandler);
            httpd_register_err_handler(_server, HTTPD_500_INTERNAL_SERVER_ERROR, errorHandler);
            httpd_queue_work(_server, captureTask, nullptr);
        }

        void onEvent(hap_event_t event, void* data)
        {
            switch (event)
            {
                case HAP_EVENT_CTRL_CONNECTED:
                    _sessions = _sessions + 1;
                    _connects = _connects + 1;
                    if (_debugLevel != DebugLevel::Off)
                        logInfo("HomeKit", "Controller connected: %s (sessions %d)", (const char*)data, (int)_sessions);
                    break;
                case HAP_EVENT_CTRL_DISCONNECTED:
                    if (_sessions > 0)
                        _sessions = _sessions - 1;
                    _disconnects = _disconnects + 1;
                    if (_debugLevel != DebugLevel::Off)
                        logInfo("HomeKit", "Controller disconnected: %s (sessions %d)", (const char*)data, (int)_sessions);
                    break;
                default:
                    break;
            }
        }

        void setDebugLevel(DebugLevel level)
        {
            _debugLevel = level;
            hap_set_debug_level(level == DebugLevel::Off ? HAP_DEBUG_LEVEL_WARN : HAP_DEBUG_LEVEL_INFO);
            if (level == DebugLevel::Http)
                hap_http_debug_enable();
            else
                hap_http_debug_disable();
        }

        DebugLevel debugLevel()
        {
            return _debugLevel;
        }

        bool stackUsage(uint32_t& used, uint32_t& size)
        {
            if (_task == nullptr)
                return false;
            auto minFree = uxTaskGetStackHighWaterMark(_task);
            if (minFree == 0)
                return false;
            size = CONFIG_HAP_HTTP_STACK_SIZE;
            used = size - minFree;
            return true;
        }

        static int openSockets()
        {
            if (_server == nullptr)
                return -1;
            int fds[CONFIG_HAP_HTTP_MAX_OPEN_SOCKETS];
            size_t count = CONFIG_HAP_HTTP_MAX_OPEN_SOCKETS;
            if (httpd_get_client_list(_server, &count, fds) != ESP_OK)
                return -1;
            return (int)count;
        }

        static void countDatabase(uint32_t& accessories, uint32_t& services, uint32_t& characteristics)
        {
            accessories = services = characteristics = 0;
            for (hap_acc_t* ha = hap_get_first_acc(); ha != nullptr; ha = hap_acc_get_next(ha))
            {
                accessories++;
                for (hap_serv_t* hs = hap_acc_get_first_serv(ha); hs != nullptr; hs = hap_serv_get_next(hs))
                {
                    services++;
                    for (hap_char_t* hc = hap_serv_get_first_char(hs); hc != nullptr; hc = hap_char_get_next(hc))
                        characteristics++;
                }
            }
        }

        void printStats()
        {
            if (_server == nullptr)
            {
                logInfo("HomeKit", "HAP server not started");
                return;
            }
            uint32_t accessories, services, characteristics;
            countDatabase(accessories, services, characteristics);
            logInfo("HomeKit", "Database: %u accessories, %u services, %u characteristics", (unsigned)accessories, (unsigned)services, (unsigned)characteristics);
            logInfo("HomeKit", "Controllers: %d paired, %d sessions (connects %u, disconnects %u)", hap_get_paired_controller_count(), (int)_sessions, (unsigned)_connects, (unsigned)_disconnects);
            logInfo("HomeKit", "Sockets: %d of %d open (port %d)", openSockets(), CONFIG_HAP_HTTP_MAX_OPEN_SOCKETS, CONFIG_HAP_HTTP_SERVER_PORT);
            logInfo("HomeKit", "Read requests: %u, longest URI %u characters (%u characteristics), last %u, limit %d",
                    (unsigned)_characteristicReads, (unsigned)_maxUriLength, (unsigned)_maxUriIds, (unsigned)_lastUriLength, CONFIG_HTTPD_MAX_URI_LEN);
            UriEstimate estimate = estimateUri();
            uint32_t average, largest;
            extrapolate(estimate, average, largest);
            logInfo("HomeKit", "Longest possible read URI: %u characters (%u devices, %u readable characteristics)",
                    (unsigned)estimate.length, (unsigned)estimate.devices, (unsigned)estimate.characteristics);
            logInfo("HomeKit", "Estimate for %u devices: about %u characters (current mix), at most %u (all like the largest device)",
                    (unsigned)TargetDevices, (unsigned)average, (unsigned)largest);
            logInfo("HomeKit", "Rejected requests: URI too long %u (max %d), header too large %u (max %d), bad request %u, other %u",
                    (unsigned)_uriTooLong, CONFIG_HTTPD_MAX_URI_LEN, (unsigned)_headerTooLarge, CONFIG_HTTPD_MAX_REQ_HDR_LEN, (unsigned)_badRequest, (unsigned)_serverError);
            uint32_t used, size;
            if (stackUsage(used, size))
                logInfo("HomeKit", "Stack: %u of %u", (unsigned)used, (unsigned)size);
            logInfo("HomeKit", "Heap: free %u, min free %u, largest block %u, PSRAM free %u",
                    (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMinFreeHeap(), (unsigned)ESP.getMaxAllocHeap(), (unsigned)ESP.getFreePsram());
            const char* level = _debugLevel == DebugLevel::Off ? "off" : (_debugLevel == DebugLevel::On ? "on" : "http");
            logInfo("HomeKit", "Debug: %s", level);
        }

        void appendHtml(std::string& html)
        {
            if (_server == nullptr)
                return;
            uint32_t accessories, services, characteristics;
            countDatabase(accessories, services, characteristics);
            html += "<br>Ger\xC3\xA4te: " + std::to_string(accessories) + ", Dienste: " + std::to_string(services) + ", Merkmale: " + std::to_string(characteristics);
            html += "<br>Verbundene Controller: " + std::to_string((int)_sessions);
            html += "<br>Offene Verbindungen: " + std::to_string(openSockets()) + " von " + std::to_string(CONFIG_HAP_HTTP_MAX_OPEN_SOCKETS);
            UriEstimate estimate = estimateUri();
            html += "<br>Lesezugriffe: " + std::to_string((unsigned)_characteristicReads) + ", l\xC3\xA4ngste URI: " + std::to_string((unsigned)_maxUriLength);
            html += " Zeichen (" + std::to_string((unsigned)_maxUriIds) + " Merkmale), m\xC3\xB6glich: " + std::to_string((unsigned)estimate.length);
            html += ", Grenze: " + std::to_string(CONFIG_HTTPD_MAX_URI_LEN);
            html += "<br>Abgewiesene Anfragen: URI zu lang " + std::to_string((unsigned)_uriTooLong);
            html += ", Header zu gro\xC3\x9F " + std::to_string((unsigned)_headerTooLarge);
            html += ", fehlerhaft " + std::to_string((unsigned)_badRequest);
            html += ", sonstige " + std::to_string((unsigned)_serverError);
        }
    } // namespace Diagnostics
} // namespace HomeKit

#endif

#if !defined(SMARTHOMEBRIDGE_DEVICESONLY) && !defined(OPENBUS_MATTER)
extern "C" size_t __wrap_httpd_req_get_url_query_len(httpd_req_t* r)
{
    HomeKit::Diagnostics::measure(r);
    return __real_httpd_req_get_url_query_len(r);
}
#endif

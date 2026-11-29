#ifndef SMARTHOMEBRIDGE_DEVICESONLY

#include "HomeKitDiagnostics.h"
#include "OpenBUS.h"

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
            html += "<br>Abgewiesene Anfragen: URI zu lang " + std::to_string((unsigned)_uriTooLong);
            html += ", Header zu gro\xC3\x9F " + std::to_string((unsigned)_headerTooLarge);
            html += ", fehlerhaft " + std::to_string((unsigned)_badRequest);
            html += ", sonstige " + std::to_string((unsigned)_serverError);
        }
    } // namespace Diagnostics
} // namespace HomeKit

#endif

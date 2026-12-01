#pragma once
#if !defined(SMARTHOMEBRIDGE_DEVICESONLY) && !defined(OPENBUS_MATTER)

// Diagnostics of the HomeKit server (console "hk stats" / "hk debug", web page /homekit)
//
// - HTTP errors of the HAP server: the precompiled esp_http_server of Arduino rejects request lines longer than
//   CONFIG_HTTPD_MAX_URI_LEN (512) with 414 and headers longer than CONFIG_HTTPD_MAX_REQ_HDR_LEN with 431. The IDF
//   log of the libraries is limited to errors, so these rejections are counted and logged here.
// - Connected controller sessions, open sockets, database size, heap, stack.

#include <Arduino.h>
#include <string>
#include <hap.h>
#include <esp_http_server.h>

namespace HomeKit
{
    namespace Diagnostics
    {
        enum class DebugLevel
        {
            Off,  // errors only
            On,   // + SDK info messages, controller connects / disconnects
            Http, // + every HAP request and response of the SDK (serial output only, a lot of data)
        };

        /// Registers the error handlers at the HAP httpd, call after hap_start()
        void start(httpd_handle_t server);
        /// Forward the HAP events (hap_register_event_handler)
        void onEvent(hap_event_t event, void* data);

        void setDebugLevel(DebugLevel level);
        DebugLevel debugLevel();

        void printStats();
        void appendHtml(std::string& html);

        /// Records the length of a read request (called from the wrapped httpd_req_get_url_query_len)
        void measure(httpd_req_t* req);

        /// Stack of the HAP httpd task: used / size, false if unknown
        bool stackUsage(uint32_t& used, uint32_t& size);
    } // namespace Diagnostics
} // namespace HomeKit

#endif

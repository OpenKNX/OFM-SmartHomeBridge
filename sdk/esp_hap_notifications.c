// Event notifications of the HAP server for bridges with many accessories
//
// Replaces hap_send_notification() of esp_hap_ip_services.c (esp-homekit-sdk). The linker redirects the SDK call
// hap_http_send_notif() to __wrap_hap_http_send_notif() (-Wl,--wrap, scripts/esp_homekit_sdk.py). This file is
// compiled into the SDK library (it needs the private SDK headers).
//
// Differences to the SDK:
// - The SDK builds every event message in a fixed 1024 byte buffer without flush. With many characteristics changing
//   at the same time (e.g. a scene switching 30 lights) the JSON generator drops parts and the message is incomplete,
//   the Home app shows wrong states. Here the message is generated into a growing buffer.
// - At most HAP_NOTIF_BATCH characteristics per message, the pending queue is emptied completely on every call. The
//   SDK takes cfg.max_event_notif_chars per call only, remaining entries waited for the next trigger. The queue size
//   (cfg.max_event_notif_chars) is independent of the message size now.
// Owner / subscription handling and the JSON format are the same as in the SDK.

#include <stdio.h>
#include <string.h>
#include <esp_heap_caps.h>
#include <esp_http_server.h>
#include <json_generator.h>
#include <hap.h>
#include <esp_mfi_base64.h>
#include <esp_mfi_debug.h>
#include <esp_hap_database.h>
#include <esp_hap_char.h>
#include <esp_hap_network_io.h>
#include <esp_hap_ip_services.h>

#ifndef HAP_NOTIF_BATCH
#define HAP_NOTIF_BATCH 32
#endif

typedef struct
{
    char *data;
    size_t length;
    size_t capacity;
    bool failed;
} notif_buffer_t;

static void notif_buffer_flush(char *buf, void *priv)
{
    notif_buffer_t *buffer = (notif_buffer_t *)priv;
    if (buffer->failed)
        return;
    size_t add = strlen(buf);
    if (buffer->length + add + 1 > buffer->capacity)
    {
        size_t capacity = buffer->capacity ? buffer->capacity : 512;
        while (buffer->length + add + 1 > capacity)
            capacity *= 2;
        // PSRAM if available (the memory macros of the project are C++ only)
        char *data = heap_caps_realloc_prefer(buffer->data, capacity, 2, MALLOC_CAP_SPIRAM, MALLOC_CAP_DEFAULT);
        if (!data)
        {
            buffer->failed = true;
            return;
        }
        buffer->data = data;
        buffer->capacity = capacity;
    }
    memcpy(buffer->data + buffer->length, buf, add + 1);
    buffer->length += add;
}

// same as hap_add_char_val_json() of esp_hap_ip_services.c (static there)
static void notif_add_value(hap_char_format_t format, char *key, hap_val_t *val, json_gen_str_t *jptr)
{
    switch (format)
    {
        case HAP_CHAR_FORMAT_BOOL:
            json_gen_obj_set_bool(jptr, key, val->b);
            break;
        case HAP_CHAR_FORMAT_UINT8:
        case HAP_CHAR_FORMAT_UINT16:
        case HAP_CHAR_FORMAT_UINT32:
        case HAP_CHAR_FORMAT_INT:
            json_gen_obj_set_int(jptr, key, val->i);
            break;
        case HAP_CHAR_FORMAT_FLOAT:
            json_gen_obj_set_float(jptr, key, val->f);
            break;
        case HAP_CHAR_FORMAT_STRING:
            if (val->s)
                json_gen_obj_set_string(jptr, key, val->s);
            else
                json_gen_obj_set_null(jptr, key);
            break;
        case HAP_CHAR_FORMAT_DATA:
        case HAP_CHAR_FORMAT_TLV8:
            if (val->d.buf)
            {
                json_gen_obj_start_long_string(jptr, key, NULL);
                uint8_t *buf = val->d.buf;
                uint32_t buflen = val->d.buflen;
                char tmp[100];
                while (buflen)
                {
                    int tmp_len = sizeof(tmp);
                    int chunk = buflen > 60 ? 60 : buflen;
                    esp_mfi_base64_encode((char *)buf, chunk, tmp, tmp_len, &tmp_len);
                    buflen -= chunk;
                    buf += chunk;
                    tmp[tmp_len] = 0;
                    json_gen_add_to_long_string(jptr, tmp);
                }
                json_gen_end_long_string(jptr);
            }
            else
                json_gen_obj_set_null(jptr, key);
            break;
        default:
            break;
    }
}

static void notif_send_batch(hap_char_t **chars, int count, bool *ctrl_connected)
{
    for (int i = 0; i < HAP_MAX_SESSIONS; i++)
    {
        hap_secure_session_t *session = hap_priv.sessions[i];
        if (!session)
            continue;
        *ctrl_connected = true;
        int fd = session->conn_identifier;

        notif_buffer_t buffer = {0};
        char chunk[256];
        json_gen_str_t jstr;
        json_gen_str_start(&jstr, chunk, sizeof(chunk), notif_buffer_flush, &buffer);
        json_gen_start_object(&jstr);
        json_gen_push_array(&jstr, "characteristics");

        bool notif_to_send = false;
        for (int j = 0; j < count; j++)
        {
            hap_char_t *hc = chars[j];
            __hap_char_t *_hc = (__hap_char_t *)hc;
            /* If the controller is the owner, dont send notification to it */
            if (hap_char_is_ctrl_owner(hc, i))
            {
                /* Since there can be only one owner, which we are anyways skipping,
                 * we can reset owner value to 0
                 */
                _hc->owner_ctrl = 0;
                continue;
            }
            if (!hap_char_is_ctrl_subscribed(hc, i))
                continue;

            json_gen_start_object(&jstr);
            hap_acc_t *ha = hap_serv_get_parent(hap_char_get_parent(hc));
            json_gen_obj_set_int(&jstr, "aid", (int)hap_acc_get_aid(ha));
            json_gen_obj_set_int(&jstr, "iid", _hc->iid);
            notif_add_value(_hc->format, "value", &_hc->val, &jstr);
            json_gen_end_object(&jstr);
            notif_to_send = true;
        }
        json_gen_pop_array(&jstr);
        json_gen_end_object(&jstr);
        json_gen_str_end(&jstr);

        if (notif_to_send && !buffer.failed && buffer.length > 0)
        {
            char header[128];
            snprintf(header, sizeof(header),
                     "EVENT/1.0 200 OK\r\nContent-Type: application/hap+json\r\nContent-Length: %d\r\n\r\n",
                     (int)buffer.length);
            hap_httpd_send(hap_priv.server, fd, header, strlen(header), 0);
            hap_httpd_send(hap_priv.server, fd, buffer.data, buffer.length, 0);
            httpd_sess_update_lru_counter(hap_priv.server, fd);
            ESP_MFI_DEBUG(ESP_MFI_DEBUG_INFO, "Notification Sent");
        }
        else if (buffer.failed)
            ESP_MFI_DEBUG(ESP_MFI_DEBUG_ERR, "Out of memory for the event notification");
        if (buffer.data)
            free(buffer.data);
    }
}

static void notif_send_pending(void *arg)
{
    hap_char_t *chars[HAP_NOTIF_BATCH];
    bool any = false;
    bool ctrl_connected = false;
    while (true)
    {
        int count = 0;
        hap_char_t *hc;
        while (count < HAP_NOTIF_BATCH && (hc = hap_get_pending_notif_char()) != NULL)
            chars[count++] = hc;
        if (count == 0)
            break;
        any = true;
        notif_send_batch(chars, count, &ctrl_connected);
    }
    if (!any)
        return;
    /* If no controller was connected and no disconnected event was sent,
     * reannaounce mDNS. That will increment state number as required
     * by HAP Spec R15.
     */
    if (!ctrl_connected && !hap_priv.disconnected_event_sent)
    {
        hap_mdns_announce(false);
        hap_priv.disconnected_event_sent = true;
    }
}

void __wrap_hap_http_send_notif(void)
{
    httpd_queue_work(hap_priv.server, notif_send_pending, NULL);
}

#ifndef SMARTHOMEBRIDGE_DEVICESONLY

#include "WebVisuBridge.h"

#include <cstring>
#include <string>

#include <NetworkModule.h>
#include <OpenBUS.h>

#include "Alarm/WebVisuAlarm.h"
#include "Dimmer/WebVisuDimmer.h"
#include "Display/WebVisuDisplay.h"
#include "DoorWindow/WebVisuDoorWindow.h"
#include "Fan/WebVisuFan.h"
#include "Jalousie/WebVisuJalousie.h"
#include "Lock/WebVisuLock.h"
#include "Media/WebVisuMedia.h"
#include "MemoryAllocator.h"
#include "RGB/WebVisuRGB.h"
#include "Rolladen/WebVisuRolladen.h"
#include "Scene/WebVisuScene.h"
#include "Switch/WebVisuSwitch.h"
#include "Thermostat/WebVisuThermostat.h"
#include "WebVisuWidgetBase.h"

#ifdef OPENBUS_WEBSERVER
#include "buildtime.h"
#include "webassets.h" // generated from web/assets/ by OGM-Common/scripts/pio/prepare.py
#endif

#if OPENBUS_LITTLE_FS
#include <LittleFS.h>
#endif

using namespace WebVisuProtocol;

namespace
{
    constexpr const char* MENU_URI = "/visu";
    constexpr const char* KEY = "visu"; // key on the UI socket
    constexpr uint32_t SUBSCRIPTION_MS = 60000;
    constexpr uint8_t MAX_TEXT = 64;           // value text and image name in a state record
    constexpr uint8_t MAX_EXT = 72;            // kind specific bytes, media title included
    constexpr size_t MAX_STATE_MESSAGE = 512;  // one state message, several devices
    constexpr uint8_t MAX_MESSAGES_PER_LOOP = 4;

    // Length of text cut to maxLen without splitting an UTF-8 sequence
    size_t utf8Cut(const char* text, size_t len, size_t maxLen)
    {
        if (len <= maxLen)
            return len;
        while (maxLen > 0 && ((uint8_t)text[maxLen] & 0xC0) == 0x80)
            maxLen--;
        return maxLen;
    }

#ifdef OPENBUS_WEBSERVER
    using OpenBUS::Network::WebStreamStatus;

    // ── Page: frame, then one line per device, then the scripts ─────────────────────
    // Only one line is held in RAM at a time, so the page size does not depend on the device count.

    const char PAGE_HEAD[] =
        "<div id='visu' class='visu'><p id='visu-info' class='visu-info'></p><div id='visu-view'></div></div>\n"
        "<script>window.VISU=";

    struct PageStream
    {
        static constexpr size_t LINE_SIZE = 320;

        WebVisuBridge* bridge;
        const char* src = nullptr; // current piece: PAGE_HEAD or line
        size_t srcLen = 0;
        size_t srcPos = 0;
        uint8_t stage = 0;
        uint16_t next = 0; // next channel in stage 2
        char line[LINE_SIZE];

        static void* operator new(size_t size) noexcept { return HS_MALLOC(size); }
        static void operator delete(void* p) { free(p); }

        explicit PageStream(WebVisuBridge* b) : bridge(b) {}

        void setLine(size_t len)
        {
            src = line;
            srcLen = len;
            srcPos = 0;
        }

        // ["channel",kind,"name"] -- the name as a JS string, safe inside <script>
        size_t deviceLine(uint16_t channelIndex, uint8_t kind, const char* name)
        {
            size_t n = (size_t)snprintf(line, LINE_SIZE, "[%u,%u,\"", (unsigned)channelIndex, (unsigned)kind);
            const size_t limit = LINE_SIZE - 8; // room for the escapes and "],\n"
            for (const char* c = name; *c && n < limit; c++)
            {
                const uint8_t ch = (uint8_t)*c;
                if (ch == '"' || ch == '\\')
                {
                    line[n++] = '\\';
                    line[n++] = (char)ch;
                }
                else if (ch == '<')
                {
                    memcpy(line + n, "\\u003c", 6);
                    n += 6;
                }
                else if (ch >= 0x20)
                    line[n++] = (char)ch;
            }
            memcpy(line + n, "\"],\n", 4);
            return n + 4;
        }

        // Next piece of the page; false = page complete
        bool refill()
        {
            for (;;)
            {
                switch (stage)
                {
                    case 0:
                        stage = 1;
                        src = PAGE_HEAD;
                        srcLen = sizeof(PAGE_HEAD) - 1;
                        srcPos = 0;
                        return true;
                    case 1:
                        if (!bridge->ready())
                        {
                            // Channels not created yet: the app shows a note and reloads
                            stage = 4;
                            setLine((size_t)snprintf(line, LINE_SIZE, "null;</script>\n"));
                            return true;
                        }
                        stage = 2;
                        next = 0;
                        setLine((size_t)snprintf(line, LINE_SIZE, "{b:%lu,d:[\n", (unsigned long)bridge->bootId()));
                        return true;
                    case 2:
                        while (next < bridge->channelCount())
                        {
                            const uint16_t channelIndex = next++;
                            KnxChannelBase* channel = bridge->channel(channelIndex);
                            WebVisuWidgetBase* widget = bridge->widget(channelIndex);
                            if (channel == nullptr || widget == nullptr)
                                continue;
                            const char* name = channel->getNameInUTF8();
                            setLine(deviceLine(channelIndex, widget->webVisuKind(), name != nullptr && *name ? name : "Unbenannt"));
                            return true;
                        }
                        stage = 3;
                        setLine((size_t)snprintf(line, LINE_SIZE, "]};</script>\n"));
                        return true;
                    case 3:
                        stage = 4;
                        continue;
                    case 4:
                        stage = 5;
                        setLine((size_t)snprintf(line, LINE_SIZE,
                                                 "<link rel='stylesheet' href='/visu/visu.css?v=%lu'>\n"
                                                 "<script src='/visu/visu.js?v=%lu' defer></script>\n",
                                                 (unsigned long)BUILD_TIMESTAMP, (unsigned long)BUILD_TIMESTAMP));
                        return true;
                    default:
                        return false;
                }
            }
        }

        static WebStreamStatus poll(void* ctx, uint8_t* buf, size_t maxLen, size_t& got)
        {
            PageStream* s = static_cast<PageStream*>(ctx);
            got = 0;
            while (got < maxLen)
            {
                if (s->srcPos >= s->srcLen && !s->refill())
                    break;
                size_t n = s->srcLen - s->srcPos;
                if (n > maxLen - got)
                    n = maxLen - got;
                memcpy(buf + got, s->src + s->srcPos, n);
                s->srcPos += n;
                got += n;
            }
            return got > 0 ? WebStreamStatus::Data : WebStreamStatus::End;
        }

        static void cleanup(void* ctx) { delete static_cast<PageStream*>(ctx); }
    };

    // ── Flash data (gzip assets), piece by piece ─────────────────────────────────────
    struct FlashStream
    {
        const uint8_t* data;
        size_t remaining;

        static void* operator new(size_t size) noexcept { return HS_MALLOC(size); }
        static void operator delete(void* p) { free(p); }

        FlashStream(const uint8_t* d, size_t len) : data(d), remaining(len) {}

        static WebStreamStatus poll(void* ctx, uint8_t* buf, size_t maxLen, size_t& got)
        {
            FlashStream* s = static_cast<FlashStream*>(ctx);
            got = s->remaining < maxLen ? s->remaining : maxLen;
            if (got == 0)
                return WebStreamStatus::End;
            memcpy(buf, s->data, got);
            s->data += got;
            s->remaining -= got;
            return WebStreamStatus::Data;
        }

        static void cleanup(void* ctx) { delete static_cast<FlashStream*>(ctx); }
    };

#if OPENBUS_LITTLE_FS
    // ── Image file in LittleFS ────────────────────────────────────────────────────────
    struct FileStream
    {
        File file;

        static void* operator new(size_t size) noexcept { return HS_MALLOC(size); }
        static void operator delete(void* p) { free(p); }

        static WebStreamStatus poll(void* ctx, uint8_t* buf, size_t maxLen, size_t& got)
        {
            FileStream* s = static_cast<FileStream*>(ctx);
            const int n = s->file.read(buf, maxLen);
            got = n > 0 ? (size_t)n : 0;
            return got > 0 ? WebStreamStatus::Data : WebStreamStatus::End;
        }

        static void cleanup(void* ctx)
        {
            FileStream* s = static_cast<FileStream*>(ctx);
            s->file.close();
            delete s;
        }
    };
#endif

    void streamAsset(OpenBUS::Network::WebResponse& res, const char* mime, const uint8_t* data, size_t length)
    {
        FlashStream* stream = new FlashStream(data, length);
        if (stream == nullptr)
        {
            res.sendOutOfMemory();
            return;
        }
        res.setContentType(mime);
        res.setHeader("Content-Encoding", "gzip");
        // The page links it with the build time as version
        res.setHeader("Cache-Control", "public, max-age=31536000, immutable");
        res.sendStreamAsync(length, FlashStream::poll, FlashStream::cleanup, stream);
    }

    // "%41b" -> "Ab"; false for an invalid escape
    bool urlDecode(const std::string& in, std::string& out)
    {
        out.clear();
        for (size_t i = 0; i < in.size(); i++)
        {
            if (in[i] != '%')
            {
                out += in[i];
                continue;
            }
            if (i + 2 >= in.size())
                return false;
            char hex[3] = {in[i + 1], in[i + 2], 0};
            char* end = nullptr;
            const long v = strtol(hex, &end, 16);
            if (end != hex + 2 || v <= 0)
                return false;
            out += (char)v;
            i += 2;
        }
        return true;
    }

    // ── Icons in the firmware (web/assets/visu_*.png, gzip) ───────────────────────────
    // The names the channels generate (TypeNN[_x].png) and the ETS defaults (BildN.png).
    // A file of the same name in LittleFS takes precedence.
    struct EmbeddedIcon
    {
        const char* name;
        const uint8_t* data;
        size_t length;
    };

    const EmbeddedIcon ICONS[] = {
        {"bild1.png", WebAssets::visu_bild1_png_gz, sizeof(WebAssets::visu_bild1_png_gz)},
        {"bild2.png", WebAssets::visu_bild2_png_gz, sizeof(WebAssets::visu_bild2_png_gz)},
        {"bild3.png", WebAssets::visu_bild3_png_gz, sizeof(WebAssets::visu_bild3_png_gz)},
        {"missing_file.png", WebAssets::visu_missing_file_png_gz, sizeof(WebAssets::visu_missing_file_png_gz)},
        {"type10.png", WebAssets::visu_type10_png_gz, sizeof(WebAssets::visu_type10_png_gz)},
        {"type11.png", WebAssets::visu_type11_png_gz, sizeof(WebAssets::visu_type11_png_gz)},
        {"type12.png", WebAssets::visu_type12_png_gz, sizeof(WebAssets::visu_type12_png_gz)},
        {"type12_a.png", WebAssets::visu_type12_a_png_gz, sizeof(WebAssets::visu_type12_a_png_gz)},
        {"type20.png", WebAssets::visu_type20_png_gz, sizeof(WebAssets::visu_type20_png_gz)},
        {"type30.png", WebAssets::visu_type30_png_gz, sizeof(WebAssets::visu_type30_png_gz)},
        {"type30_a.png", WebAssets::visu_type30_a_png_gz, sizeof(WebAssets::visu_type30_a_png_gz)},
        {"type31.png", WebAssets::visu_type31_png_gz, sizeof(WebAssets::visu_type31_png_gz)},
        {"type31_a.png", WebAssets::visu_type31_a_png_gz, sizeof(WebAssets::visu_type31_a_png_gz)},
        {"type32.png", WebAssets::visu_type32_png_gz, sizeof(WebAssets::visu_type32_png_gz)},
        {"type32_a.png", WebAssets::visu_type32_a_png_gz, sizeof(WebAssets::visu_type32_a_png_gz)},
        {"type40.png", WebAssets::visu_type40_png_gz, sizeof(WebAssets::visu_type40_png_gz)},
        {"type41.png", WebAssets::visu_type41_png_gz, sizeof(WebAssets::visu_type41_png_gz)},
        {"type50.png", WebAssets::visu_type50_png_gz, sizeof(WebAssets::visu_type50_png_gz)},
        {"type60_0.png", WebAssets::visu_type60_0_png_gz, sizeof(WebAssets::visu_type60_0_png_gz)},
        {"type60_1.png", WebAssets::visu_type60_1_png_gz, sizeof(WebAssets::visu_type60_1_png_gz)},
        {"type60_2.png", WebAssets::visu_type60_2_png_gz, sizeof(WebAssets::visu_type60_2_png_gz)},
        {"type60_3.png", WebAssets::visu_type60_3_png_gz, sizeof(WebAssets::visu_type60_3_png_gz)},
        {"type60_4.png", WebAssets::visu_type60_4_png_gz, sizeof(WebAssets::visu_type60_4_png_gz)},
        {"type60_5.png", WebAssets::visu_type60_5_png_gz, sizeof(WebAssets::visu_type60_5_png_gz)},
        {"type60_6.png", WebAssets::visu_type60_6_png_gz, sizeof(WebAssets::visu_type60_6_png_gz)},
        {"type60_8.png", WebAssets::visu_type60_8_png_gz, sizeof(WebAssets::visu_type60_8_png_gz)},
        {"type60_9.png", WebAssets::visu_type60_9_png_gz, sizeof(WebAssets::visu_type60_9_png_gz)},
        {"type70_0.png", WebAssets::visu_type70_0_png_gz, sizeof(WebAssets::visu_type70_0_png_gz)},
        {"type70_1.png", WebAssets::visu_type70_1_png_gz, sizeof(WebAssets::visu_type70_1_png_gz)},
        {"type70_2.png", WebAssets::visu_type70_2_png_gz, sizeof(WebAssets::visu_type70_2_png_gz)},
        {"type70_3.png", WebAssets::visu_type70_3_png_gz, sizeof(WebAssets::visu_type70_3_png_gz)},
        {"type70_4.png", WebAssets::visu_type70_4_png_gz, sizeof(WebAssets::visu_type70_4_png_gz)},
        {"type70_5.png", WebAssets::visu_type70_5_png_gz, sizeof(WebAssets::visu_type70_5_png_gz)},
        {"type70_6.png", WebAssets::visu_type70_6_png_gz, sizeof(WebAssets::visu_type70_6_png_gz)},
        {"type80.png", WebAssets::visu_type80_png_gz, sizeof(WebAssets::visu_type80_png_gz)},
        {"type90.png", WebAssets::visu_type90_png_gz, sizeof(WebAssets::visu_type90_png_gz)},
        {"type90_a.png", WebAssets::visu_type90_a_png_gz, sizeof(WebAssets::visu_type90_a_png_gz)},
        {"type91.png", WebAssets::visu_type91_png_gz, sizeof(WebAssets::visu_type91_png_gz)},
        {"type91_a.png", WebAssets::visu_type91_a_png_gz, sizeof(WebAssets::visu_type91_a_png_gz)},
        {"type92.png", WebAssets::visu_type92_png_gz, sizeof(WebAssets::visu_type92_png_gz)},
        {"type92_a.png", WebAssets::visu_type92_a_png_gz, sizeof(WebAssets::visu_type92_a_png_gz)},
    };

    const EmbeddedIcon* findIcon(const std::string& name)
    {
        for (const EmbeddedIcon& icon : ICONS)
            if (strcasecmp(icon.name, name.c_str()) == 0)
                return &icon;
        return nullptr;
    }

    bool endsWith(const std::string& name, const char* suffix)
    {
        const size_t n = strlen(suffix);
        return name.size() >= n && strcasecmp(name.c_str() + name.size() - n, suffix) == 0;
    }

    const char* imageMime(const std::string& name)
    {
        if (endsWith(name, ".svg"))
            return "image/svg+xml";
        if (endsWith(name, ".jpg") || endsWith(name, ".jpeg"))
            return "image/jpeg";
        if (endsWith(name, ".gif"))
            return "image/gif";
        if (endsWith(name, ".webp"))
            return "image/webp";
        return "image/png";
    }

#if OPENBUS_LITTLE_FS
    // Image in the root or in /icons of LittleFS; the ETS name may differ in case from the file
    File openImage(const std::string& name)
    {
        static const char* const DIRS[] = {"/", "/icons/"};
        for (const char* dir : DIRS)
        {
            const std::string path = std::string(dir) + name;
            if (LittleFS.exists(path.c_str()))
                return LittleFS.open(path.c_str(), "r");
        }
        for (const char* dir : DIRS)
        {
            File root = LittleFS.open(dir, "r");
            if (!root || !root.isDirectory())
                continue;
            for (File f = root.openNextFile(); f; f = root.openNextFile())
            {
                const char* base = strrchr(f.name(), '/');
                base = base != nullptr ? base + 1 : f.name();
                if (!f.isDirectory() && strcasecmp(base, name.c_str()) == 0)
                {
                    const std::string path = std::string(dir) + base;
                    f.close();
                    root.close();
                    return LittleFS.open(path.c_str(), "r");
                }
                f.close();
            }
            root.close();
        }
        return File();
    }
#endif

    void handleImage(OpenBUS::Network::WebRequest& req, OpenBUS::Network::WebResponse& res)
    {
        static const char PREFIX[] = "/visu/img/";
        std::string uri = req.getUri();
        const size_t query = uri.find('?');
        if (query != std::string::npos)
            uri.resize(query);

        std::string name;
        if (uri.size() <= sizeof(PREFIX) - 1 || !urlDecode(uri.substr(sizeof(PREFIX) - 1), name) ||
            name.find("..") != std::string::npos || name.find('/') != std::string::npos)
        {
            res.setStatus(400);
            res.setContentType("text/plain");
            res.send("Invalid image");
            return;
        }

#if OPENBUS_LITTLE_FS
        File file = openImage(name);
        if (file)
        {
            FileStream* stream = new FileStream();
            if (stream == nullptr)
            {
                file.close();
                res.sendOutOfMemory();
                return;
            }
            stream->file = file;
            res.setContentType(imageMime(name));
            res.setHeader("Cache-Control", "public, max-age=86400");
            res.sendStreamAsync(stream->file.size(), FileStream::poll, FileStream::cleanup, stream);
            return;
        }
#endif
        const EmbeddedIcon* icon = findIcon(name);
        if (icon == nullptr)
            icon = findIcon("missing_file.png");
        FlashStream* stream = new FlashStream(icon->data, icon->length);
        if (stream == nullptr)
        {
            res.sendOutOfMemory();
            return;
        }
        res.setContentType("image/png");
        res.setHeader("Content-Encoding", "gzip");
        res.setHeader("Cache-Control", "public, max-age=86400"); // not immutable: an upload to LittleFS may replace it
        res.sendStreamAsync(icon->length, FlashStream::poll, FlashStream::cleanup, stream);
    }
#endif // OPENBUS_WEBSERVER
} // namespace

// ── Devices ──────────────────────────────────────────────────────────────────────

template <class TWidget, class TChannel>
TWidget* WebVisuBridge::addWidget(TChannel& channel, uint8_t channelIndex)
{
    TWidget* widget = new TWidget(this);
    if (_widgets != nullptr && channelIndex < _channelCount)
        _widgets[channelIndex] = widget;
    channel.add(widget);
    return widget;
}

SwitchBridge* WebVisuBridge::createSwitch(KnxChannelSwitch& channel, uint8_t _channelIndex, uint8_t deviceType)
{
    return addWidget<WebVisuSwitch>(channel, _channelIndex);
}

DimmerBridge* WebVisuBridge::createDimmer(KnxChannelDimmer& channel, uint8_t _channelIndex, uint8_t deviceType)
{
    return addWidget<WebVisuDimmer>(channel, _channelIndex);
}

RGBBridge* WebVisuBridge::createRGB(KnxChannelRGB& channel, uint8_t _channelIndex, uint8_t deviceType)
{
    return addWidget<WebVisuRGB>(channel, _channelIndex);
}

SceneBridge* WebVisuBridge::createScene(KnxChannelScene& channel, uint8_t _channelIndex, uint8_t deviceType)
{
    return addWidget<WebVisuScene>(channel, _channelIndex);
}

RolladenBridge* WebVisuBridge::createJalousien(KnxChannelJalousie& channel, uint8_t _channelIndex, uint8_t deviceType)
{
    return addWidget<WebVisuJalousie>(channel, _channelIndex);
}

RolladenBridge* WebVisuBridge::createRolladen(KnxChannelRolladen& channel, uint8_t _channelIndex, uint8_t deviceType)
{
    return addWidget<WebVisuRolladen>(channel, _channelIndex);
}

ThermostatBridge* WebVisuBridge::createThermostat(KnxChannelThermostat& channel, uint8_t _channelIndex, uint8_t deviceType)
{
    return addWidget<WebVisuThermostat>(channel, _channelIndex);
}

DeviceBridge* WebVisuBridge::createDisplay(KnxChannelDisplay& channel, uint8_t _channelIndex, uint8_t deviceType)
{
    return addWidget<WebVisuDisplay>(channel, _channelIndex);
}

AlarmBridge* WebVisuBridge::createSensor(KnxChannelAlarm& channel, uint8_t _channelIndex, uint8_t deviceType)
{
    return addWidget<WebVisuAlarm>(channel, _channelIndex);
}

FanBridge* WebVisuBridge::createFan(KnxChannelFan& channel, uint8_t _channelIndex, uint8_t deviceType)
{
    return addWidget<WebVisuFan>(channel, _channelIndex);
}

DoorWindowBridge* WebVisuBridge::createDoorWindow(KnxChannelDoorWindow& channel, uint8_t _channelIndex, uint8_t deviceType)
{
    return addWidget<WebVisuDoorWindow>(channel, _channelIndex);
}

MediaBridge* WebVisuBridge::createMedia(KnxChannelMedia& channel, uint8_t _channelIndex, uint8_t deviceType)
{
    return addWidget<WebVisuMedia>(channel, _channelIndex);
}

LockBridge* WebVisuBridge::createLock(KnxChannelLock& channel, uint8_t _channelIndex, uint8_t deviceType)
{
    return addWidget<WebVisuLock>(channel, _channelIndex);
}

KnxChannelBase* WebVisuBridge::channel(uint16_t channelIndex) const
{
    if (_bridge == nullptr || channelIndex >= _channelCount)
        return nullptr;
    return _bridge->getChannel((uint8_t)channelIndex);
}

WebVisuWidgetBase* WebVisuBridge::widget(uint16_t channelIndex) const
{
    if (_widgets == nullptr || channelIndex >= _channelCount)
        return nullptr;
    return _widgets[channelIndex];
}

// ── Lifecycle ────────────────────────────────────────────────────────────────────

const std::string WebVisuBridge::name()
{
    return "WebVisuBridge";
}

void WebVisuBridge::initialize(SmartHomeBridgeModule* bridge)
{
    // Before the channels are created: they register their widgets here
    _bridge = bridge;
    _channelCount = bridge->getNumberOfChannels();
    if (_channelCount > MAX_CHANNELS)
        _channelCount = MAX_CHANNELS;
    _widgets = (WebVisuWidgetBase**)HS_CALLOC(_channelCount ? _channelCount : 1, sizeof(WebVisuWidgetBase*));
    if (_widgets == nullptr)
        _channelCount = 0;
#ifdef ARDUINO_ARCH_ESP32
    _bootId = esp_random();
#else
    _bootId = micros() ^ ((uint32_t)millis() << 16);
#endif
}

void WebVisuBridge::start(SmartHomeBridgeModule* bridge)
{
    _changedHandler = [this](KnxChannelBase& changed) {
        markChanged((uint8_t)changed.channelIndex());
    };
    for (uint16_t i = 0; i < _channelCount; i++)
    {
        KnxChannelBase* ch = channel(i);
        if (ch != nullptr && _widgets[i] != nullptr)
            ch->addChangedHandler(_changedHandler);
    }

    _txCapacity = MAX_STATE_MESSAGE;
#ifdef OPENBUS_WEBSERVER
    // The queue takes "visu:" plus the message in one piece
    const size_t queueMax = openbusNetwork.webserver.ui.maxMessage();
    if (queueMax > 0 && queueMax - 5 < _txCapacity)
        _txCapacity = queueMax - 5;
#endif
    _txBuffer = (uint8_t*)HS_MALLOC(_txCapacity);
    if (_txBuffer == nullptr)
    {
        logError("WebVisu", "no memory for the send buffer, visualisation disabled");
        return;
    }
    _ready = true;
}

void WebVisuBridge::loop()
{
    if (!_ready)
        return;

    if (_helloRequested.exchange(false))
    {
        _subscribed = true;
        _subscribedAt = millis();
        _helloPending = true;
        markAll();
    }
    if (_keepAliveSeen.exchange(false))
    {
        _subscribed = true;
        _subscribedAt = millis();
    }

    processCommands();

    if (!_subscribed)
        return;
    if (millis() - _subscribedAt > SUBSCRIPTION_MS)
    {
        // No visu page left: stop sending, a new page asks for everything anyway
        _subscribed = false;
        _helloPending = false;
        return;
    }

    if (_helloPending)
    {
        if (!sendHello())
            return; // queue full, next loop
        _helloPending = false;
    }
    sendUpdates();
}

// ── Web pages ────────────────────────────────────────────────────────────────────

void WebVisuBridge::registerWebPages()
{
#ifdef OPENBUS_WEBSERVER
    auto& webserver = openbusNetwork.webserver;
    webserver.addMenuItem("Visualisierung", MENU_URI, 51);

    webserver.addRoute(OpenBUS::Network::WEB_GET, MENU_URI, [this](OpenBUS::Network::WebRequest&, OpenBUS::Network::WebResponse& res) {
        PageStream* stream = new PageStream(this);
        if (stream == nullptr)
        {
            res.sendOutOfMemory();
            return;
        }
        res.setLayout(true);
        res.setActiveMenu(MENU_URI);
        res.setHeader("Cache-Control", "no-store"); // the device list belongs to this boot
        res.sendStreamAsync(PageStream::poll, PageStream::cleanup, stream);
    });
    webserver.addRoute(OpenBUS::Network::WEB_GET, "/visu/visu.js", [](OpenBUS::Network::WebRequest&, OpenBUS::Network::WebResponse& res) {
        streamAsset(res, WebAssets::visu_js_mime, WebAssets::visu_js_gz, sizeof(WebAssets::visu_js_gz));
    });
    webserver.addRoute(OpenBUS::Network::WEB_GET, "/visu/visu.css", [](OpenBUS::Network::WebRequest&, OpenBUS::Network::WebResponse& res) {
        streamAsset(res, WebAssets::visu_css_mime, WebAssets::visu_css_gz, sizeof(WebAssets::visu_css_gz));
    });
    webserver.addRoute(OpenBUS::Network::WEB_GET, "/visu/img/*", handleImage);
    // Former address of the alpha version
    webserver.addRoute(OpenBUS::Network::WEB_GET, "/devices", OpenBUS::Network::Webserver::Redirect(MENU_URI));

    webserver.ui.receiveMessage([this](const char* key, const char* data, size_t len) {
        if (strcmp(key, KEY) == 0)
            receive(data, len);
    });
#endif
}

// ── Receiving ────────────────────────────────────────────────────────────────────

// Network callback (RP2040: ethernet IRQ): decode, record, no allocation
void WebVisuBridge::receive(const char* data, size_t len)
{
    // One char per byte: chars >= 0x80 arrive as two UTF-8 bytes
    uint8_t msg[RX_SLOT_SIZE];
    size_t n = 0;
    for (size_t i = 0; i < len; i++)
    {
        if (n >= sizeof(msg))
            return; // longer than any command
        const uint8_t c = (uint8_t)data[i];
        if (c < 0x80)
            msg[n++] = c;
        else if ((c & 0xFE) == 0xC2 && i + 1 < len)
            msg[n++] = (uint8_t)(((c & 0x1F) << 6) | ((uint8_t)data[++i] & 0x3F));
        else
            return;
    }
    if (n == 0)
        return;

    switch (msg[0])
    {
        case ClientHello:
            _helloRequested = true;
            break;
        case ClientKeepAlive:
            _keepAliveSeen = true;
            break;
        case ClientCommand:
        {
            const uint8_t head = _rxHead;
            const uint8_t nextHead = (uint8_t)((head + 1) % RX_SLOTS);
            if (nextHead == _rxTail)
                return; // full: the user clicks faster than the loop runs, drop
            _rx[head].len = (uint8_t)n;
            memcpy(_rx[head].data, msg, n);
            _rxHead = nextHead;
            break;
        }
    }
}

void WebVisuBridge::processCommands()
{
    while (_rxTail != _rxHead)
    {
        const RxSlot& slot = _rx[_rxTail];
        runCommand(slot.data, slot.len);
        _rxTail = (uint8_t)((_rxTail + 1) % RX_SLOTS);
    }
}

void WebVisuBridge::runCommand(const uint8_t* data, size_t len)
{
    // [ClientCommand][channel][op][args]
    if (len < 3)
        return;
    const uint8_t channelIndex = data[1];
    const uint8_t op = data[2];
    KnxChannelBase* ch = channel(channelIndex);
    WebVisuWidgetBase* w = widget(channelIndex);
    if (ch == nullptr || w == nullptr)
        return;

    if (op == OpClick)
    {
        if (ch->supportMainFunctionClick())
            ch->commandMainFunctionClick();
        return;
    }
    if (!w->webVisuCommand(op, data + 3, len - 3))
        logDebug("WebVisu", "channel %u: command %u not supported", (unsigned)channelIndex + 1, (unsigned)op);
}

// ── Sending ──────────────────────────────────────────────────────────────────────

void WebVisuBridge::markChanged(uint8_t channelIndex)
{
    _pending[channelIndex >> 5].fetch_or(1u << (channelIndex & 31));
    _anyPending = true;
}

void WebVisuBridge::markAll()
{
    for (uint16_t i = 0; i < _channelCount; i++)
        if (_widgets[i] != nullptr)
            markChanged((uint8_t)i);
}

bool WebVisuBridge::takePending(uint8_t channelIndex)
{
    const uint32_t bit = 1u << (channelIndex & 31);
    return (_pending[channelIndex >> 5].fetch_and(~bit) & bit) != 0;
}

bool WebVisuBridge::sendHello()
{
#ifdef OPENBUS_WEBSERVER
    const uint8_t msg[6] = {MsgHello, (uint8_t)_bootId, (uint8_t)(_bootId >> 8), (uint8_t)(_bootId >> 16), (uint8_t)(_bootId >> 24), (uint8_t)_channelCount};
    if (openbusNetwork.webserver.ui.trySendBinaryMessage(KEY, nullptr, 0, msg, sizeof(msg)))
        return true;
    if (!openbusNetwork.webserver.ui.hasClients())
        _subscribed = false; // the page is gone
#endif
    return false;
}

bool WebVisuBridge::flush(size_t used)
{
#ifdef OPENBUS_WEBSERVER
    return openbusNetwork.webserver.ui.trySendBinaryMessage(KEY, nullptr, 0, _txBuffer, used);
#else
    return false;
#endif
}

// Packs the changed devices into as few messages as the queue takes; what does not go out stays pending
void WebVisuBridge::sendUpdates()
{
    if (!_anyPending.exchange(false))
        return;

    uint8_t batch[255]; // channels in the message being built
    uint8_t count = 0;
    size_t used = 2;
    uint8_t messages = 0;
    _txBuffer[0] = MsgState;

    auto restore = [&](int extra) {
        for (uint8_t i = 0; i < count; i++)
            markChanged(batch[i]);
        if (extra >= 0)
            markChanged((uint8_t)extra);
        _anyPending = true;
    };

    for (uint16_t i = 0; i < _channelCount; i++)
    {
        const uint8_t channelIndex = (uint8_t)i;
        if (!takePending(channelIndex))
            continue;

        size_t len = encodeRecord(channelIndex, _txBuffer + used, _txCapacity - used);
        if (len == 0 && count > 0)
        {
            // Message full: send it and start the next one
            _txBuffer[1] = count;
            if (!flush(used))
            {
                restore(channelIndex);
                return;
            }
            count = 0;
            used = 2;
            if (++messages >= MAX_MESSAGES_PER_LOOP)
            {
                restore(channelIndex); // the rest follows in the next loop
                return;
            }
            len = encodeRecord(channelIndex, _txBuffer + used, _txCapacity - used);
        }
        if (len == 0)
            continue; // cannot happen with the limits above
        used += len;
        batch[count++] = channelIndex;
        if (count == 255)
        {
            _txBuffer[1] = count;
            if (!flush(used))
            {
                restore(-1);
                return;
            }
            count = 0;
            used = 2;
        }
    }

    if (count > 0)
    {
        _txBuffer[1] = count;
        if (!flush(used))
            restore(-1);
    }
}

// [ch][flags][imgLen][img][valLen][val][extLen][ext]; 0 = does not fit
size_t WebVisuBridge::encodeRecord(uint8_t channelIndex, uint8_t* buf, size_t maxLen)
{
    KnxChannelBase* ch = channel(channelIndex);
    WebVisuWidgetBase* w = widget(channelIndex);
    if (ch == nullptr || w == nullptr)
        return 0;

    uint8_t ext[MAX_EXT];
    const size_t extLen = w->webVisuEncodeState(ext, sizeof(ext));
    const MainFunctionStateImage image = ch->mainFunctionImage();
    const std::string value = ch->currentValueAsString();
    const size_t imgLen = utf8Cut(image.imageFile.c_str(), image.imageFile.size(), MAX_TEXT);
    const size_t valLen = utf8Cut(value.c_str(), value.size(), MAX_TEXT);

    const size_t total = 5 + imgLen + valLen + extLen;
    if (total > maxLen)
        return 0;

    uint8_t flags = 0;
    if (ch->mainFunctionValue())
        flags |= FlagOn;
    if (image.allowRecolor)
        flags |= FlagRecolor;
    if (ch->supportMainFunctionClick())
        flags |= FlagClick;

    uint8_t* p = buf;
    *p++ = channelIndex;
    *p++ = flags;
    *p++ = (uint8_t)imgLen;
    memcpy(p, image.imageFile.data(), imgLen);
    p += imgLen;
    *p++ = (uint8_t)valLen;
    memcpy(p, value.data(), valLen);
    p += valLen;
    *p++ = (uint8_t)extLen;
    memcpy(p, ext, extLen);
    return total;
}

#endif

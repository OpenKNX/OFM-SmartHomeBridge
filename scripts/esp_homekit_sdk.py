# Builds the Espressif HomeKit SDK (esp-homekit-sdk) for the HomeKit bridge.
#
# The SDK is a set of ESP-IDF components without a PlatformIO manifest, so it can not be a normal
# library dependency. This script (library.json "build.extraScript") downloads the pinned commit
# once into the PlatformIO cache and compiles the needed sources into a static library. The
# components the SDK depends on (esp_http_server, mdns, libsodium, json_parser, json_generator,
# mbedtls, nvs_flash) are part of the precompiled Arduino IDF libraries.
#
# Pinned commit: last master state that uses json_parser 1.0.x / json_generator 1.1.x -- these are
# the versions in the Arduino IDF libraries (the next commit moves to the 2.x API).
#
# Sources that are not used:
#   esp_hap_mdns.c  - replaced by src/HomeKitSdk/HomeKitSdkPlatform.cpp: the SDK calls mdns_init() itself
#                     and renames the host to "MyHost", the OpenBUS network module owns mDNS.
#   hap_platform_memory.c - replaced by src/HomeKitSdk/HomeKitSdkPlatform.cpp: allocations use PSRAM
#                     (HS_MALLOC / HS_CALLOC of MemoryAllocator.h) when the board has it.
#   hap_send_notification() (in esp_hap_ip_services.c) - replaced by sdk/esp_hap_notifications.c via
#                     -Wl,--wrap=hap_http_send_notif: the SDK builds event messages in a fixed 1024 byte buffer,
#                     too small for bridges with many accessories. The file is compiled into the SDK library.
#   esp_mfi_i2c.c   - MFi coprocessor only, uses the legacy I2C driver which conflicts with the
#                     new driver of Arduino at runtime.
#   shatest.c       - test program with main()
#
# Settings (build_flags of the application, the defaults are set below):
#   -D CONFIG_HAP_HTTP_SERVER_PORT=8080      HAP port (HomeSpan used 8080 too)
#   -D CONFIG_HAP_HTTP_MAX_OPEN_SOCKETS=4    parallel HomeKit controller connections
#   -D CONFIG_HAP_HTTP_STACK_SIZE=12288      stack of the HAP httpd task (pair setup / SRP runs there)
#
# Local SDK checkout instead of the download (development): environment variable
# OPENBUS_ESP_HOMEKIT_SDK_DIR=<path of the esp-homekit-sdk repository>

Import("env")
Import("pio_lib_builder")

import os
import shutil
import sys
import tarfile
import tempfile
import urllib.request

from SCons.Script import DefaultEnvironment

SDK_COMMIT = "676fabac4a4a05184be020611cb069faa0016411"
SDK_VERSION = "4.0"
SDK_URL = "https://github.com/espressif/esp-homekit-sdk/archive/%s.tar.gz" % SDK_COMMIT

DEFAULT_CONFIG = {
    "CONFIG_HAP_HTTP_STACK_SIZE": "12288",
    "CONFIG_HAP_HTTP_SERVER_PORT": "8080",
    "CONFIG_HAP_HTTP_CONTROL_PORT": "32859",
    "CONFIG_HAP_HTTP_MAX_OPEN_SOCKETS": "4",
    "CONFIG_HAP_HTTP_MAX_URI_HANDLERS": "16",
}
DEFAULT_STRING_CONFIG = {
    "CONFIG_HAP_PLATFORM_DEF_NVS_RUNTIME_PARTITION": "nvs",
    "CONFIG_HAP_PLATFORM_DEF_NVS_FACTORY_PARTITION": "factory_nvs",
}


def defined_macros(e):
    names = set()
    for item in e.get("CPPDEFINES", []):
        if isinstance(item, (list, tuple)):
            names.add(str(item[0]))
        else:
            names.add(str(item).split("=", 1)[0])
    return names


def fetch_sdk():
    local = os.environ.get("OPENBUS_ESP_HOMEKIT_SDK_DIR")
    if local:
        return os.path.abspath(local)

    target = os.path.join(env.subst("$PROJECT_CORE_DIR"), ".cache", "esp-homekit-sdk", SDK_COMMIT)
    marker = os.path.join(target, ".complete")
    if os.path.isfile(marker):
        return target

    print("Downloading esp-homekit-sdk %s ..." % SDK_COMMIT[:8])
    parent = os.path.dirname(target)
    os.makedirs(parent, exist_ok=True)
    work = tempfile.mkdtemp(prefix="esp-homekit-sdk-", dir=parent)
    try:
        archive = os.path.join(work, "sdk.tar.gz")
        with urllib.request.urlopen(SDK_URL, timeout=120) as response, open(archive, "wb") as out:
            shutil.copyfileobj(response, out)
        extract = os.path.join(work, "x")
        with tarfile.open(archive, "r:gz") as tar:
            if hasattr(tarfile, "data_filter"):
                tar.extractall(extract, filter="data")
            else:
                tar.extractall(extract)
        roots = os.listdir(extract)
        if len(roots) != 1:
            raise RuntimeError("unexpected archive layout")
        if os.path.isdir(target):
            shutil.rmtree(target)
        os.replace(os.path.join(extract, roots[0]), target)
        with open(marker, "w") as f:
            f.write(SDK_COMMIT + "\n")
    except Exception as e:
        sys.stderr.write("Error: esp-homekit-sdk download failed (%s): %s\n" % (SDK_URL, e))
        env.Exit(1)
    finally:
        shutil.rmtree(work, ignore_errors=True)
    return target


def build_sdk():
    if env.get("PIOPLATFORM") != "espressif32":
        return
    # esp_http_server from source (only when enabled by the application, see esp_http_server.py), before the SDK:
    # the libraries are prepended, the server has to be linked after its users
    env.SConscript("esp_http_server.py", exports={"env": env, "openbus_httpd_mode": "build"})
    macros = defined_macros(env)
    if "SMARTHOMEBRIDGE_DEVICESONLY" in macros:
        return
    # Matter build: HomeKit is not part of the firmware (SmartHomeBridgeModule starts only the Matter bridge)
    if "OPENBUS_MATTER" in macros:
        return

    sdk = fetch_sdk()
    hk = os.path.join(sdk, "components", "homekit")
    if not os.path.isdir(os.path.join(hk, "esp_hap_core")):
        sys.stderr.write("Error: esp-homekit-sdk not found in %s\n" % sdk)
        env.Exit(1)

    public_includes = [
        os.path.join(hk, "esp_hap_core", "include"),
        os.path.join(hk, "esp_hap_platform", "include"),
        os.path.join(hk, "esp_hap_apple_profiles", "include"),
    ]
    private_includes = [
        os.path.join(hk, "esp_hap_core", "src", "priv_includes"),
        os.path.join(hk, "hkdf-sha", "include"),
        os.path.join(hk, "mu_srp"),
    ]

    config = []
    for name, value in DEFAULT_CONFIG.items():
        if name not in macros:
            config.append((name, value))
    for name, value in DEFAULT_STRING_CONFIG.items():
        if name not in macros:
            config.append((name, env.StringifyMacro(value)))

    # The SDK and the bridge code see the same configuration
    env.Append(CPPPATH=public_includes, CPPDEFINES=config)

    sdk_env = env.Clone()
    sdk_env.Append(
        CPPPATH=private_includes,
        CPPDEFINES=[("MFI_VER", env.StringifyMacro("%s-%s" % (SDK_VERSION, SDK_COMMIT[:7])))],
        CCFLAGS=["-Wno-unused-function", "-Wno-unused-variable", "-Wno-format", "-Wno-error"],
    )
    src_filter = [
        "-<*>",
        "+<esp_hap_core/src/*.c>",
        "-<esp_hap_core/src/esp_hap_mdns.c>",
        "+<esp_hap_platform/src/*.c>",
        "-<esp_hap_platform/src/esp_mfi_i2c.c>",
        "-<esp_hap_platform/src/hap_platform_memory.c>",
        "+<esp_hap_apple_profiles/src/*.c>",
        "+<hkdf-sha/upstream/*.c>",
        "-<hkdf-sha/upstream/shatest.c>",
        "+<mu_srp/mu_srp.c>",
    ]
    # own SDK sources (sdk/ of this library, they use the private SDK headers) in the same library, so the
    # linker finds the wrapped functions while it resolves the SDK objects
    library_dir = pio_lib_builder.path
    build_dir = os.path.join("$BUILD_DIR", "esp-homekit-sdk")
    nodes = sdk_env.CollectBuildFiles(build_dir, hk, src_filter)
    nodes += sdk_env.CollectBuildFiles(os.path.join(build_dir, "openbus"), os.path.join(library_dir, "sdk"), ["+<*.c>"])
    lib = sdk_env.BuildLibrary(build_dir, hk, src_filter, nodes)
    DefaultEnvironment().Prepend(LIBS=[lib])
    DefaultEnvironment().Append(LINKFLAGS=[
        # event notifications (sdk/esp_hap_notifications.c)
        "-Wl,--wrap=hap_http_send_notif",
        # diagnostics: length of the read requests (src/HomeKitSdk/HomeKitDiagnostics.cpp)
        "-Wl,--wrap=httpd_req_get_url_query_len",
    ])


build_sdk()

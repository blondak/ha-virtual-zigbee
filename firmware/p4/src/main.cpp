#include <algorithm>
#include <array>
#include <cctype>
#include <cstdarg>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#include "driver/uart.h"
#include "driver/usb_serial_jtag.h"
#include "cJSON.h"
#include "esp_app_desc.h"
#include "esp_check.h"
#include "esp_crt_bundle.h"
#include "esp_err.h"
#include "esp_eth.h"
#include "esp_eth_mac_esp.h"
#include "esp_eth_phy.h"
#include "esp_event.h"
#include "esp_http_client.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "mqtt_client.h"
#include "esp_netif.h"
#include "esp_netif_defaults.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "esp_random.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_websocket_client.h"
#include "mbedtls/md.h"
#include "mbedtls/base64.h"
#include "mbedtls/pk.h"
#include "mbedtls/pkcs5.h"
#include "mbedtls/sha256.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "usb/usb_host.h"

#include "web_assets.h"

#include "zigbee_mirror/bridge_logic.h"
#include "zigbee_mirror/config.h"
#include "zigbee_mirror/ha_rest_api.h"
#include "zigbee_mirror/ha_ws_messages.h"
#include "zigbee_mirror/mapping.h"
#include "zigbee_mirror/mqtt_telemetry.h"
#include "zigbee_mirror/ota_protocol.h"
#include "zigbee_mirror/update_manifest.h"
#include "zigbee_mirror/uart_frame.h"

#ifndef ZM_WEB_LOG_SINK_ENABLED
#define ZM_WEB_LOG_SINK_ENABLED 0
#endif

namespace {

constexpr const char *kTag = "p4_host";
constexpr size_t kOtaChunkSize = 4096;
constexpr size_t kUpdateManifestMaxBytes = 65536;
constexpr uint32_t kUpdateHttpTimeoutMs = 120000;
constexpr uint32_t kUpdateInitialCheckDelayMs = 30000;
constexpr uint32_t kUpdateAutomaticCheckIntervalMs = 24U * 60U * 60U * 1000U;
constexpr uint32_t kUpdateTaskStackSize = 12288;
constexpr uint32_t kUpdateSchedulerTaskStackSize = 4096;
constexpr uint32_t kMqttManagerTaskStackSize = 8192;
constexpr uint32_t kMqttMinimumPublishIntervalMs = 1000;
constexpr uint32_t kMqttNetworkWaitMs = 5000;
constexpr uint32_t kMqttDefaultHeartbeatSeconds = 60;
constexpr uint32_t kMqttMinHeartbeatSeconds = 10;
constexpr uint32_t kMqttMaxHeartbeatSeconds = 3600;
constexpr size_t kMqttConfigJsonBodyLimit = 16384;
constexpr size_t kMqttMaxHostnameLength = 253;
constexpr size_t kMqttMaxUsernameLength = 128;
constexpr size_t kMqttMaxPasswordLength = 256;
constexpr size_t kMqttMaxCaCertLength = 3999;
constexpr size_t kMqttMaxTopicLength = 128;
constexpr size_t kSmallJsonBodyLimit = 1024;
constexpr size_t kConfigJsonBodyLimit = 32768;
constexpr size_t kNetworkConfigJsonBodyLimit = 1024;
constexpr size_t kHaHttpMaxResponseBytes = 196608;
constexpr size_t kHaStatesMaxSourceBytes = 2 * 1024 * 1024;
constexpr size_t kHaStatesMaxObjectBytes = 65536;
constexpr uint32_t kRestartDelayMs = 1000;
constexpr uint32_t kHaHttpTimeoutMs = 10000;
constexpr uint32_t kHaStateHttpTimeoutMs = 5000;
constexpr uint32_t kHaEntitiesHttpTimeoutMs = 60000;
constexpr uint32_t kHaServiceHttpTimeoutMs = 10000;
constexpr uint32_t kUsbHostEventTaskStackSize = 4096;
constexpr uint32_t kH2UartListenerTaskStackSize = 4096;
constexpr uint32_t kH2ZigbeeCommandDispatchTaskStackSize = 8192;
constexpr uint32_t kHaStateMonitorTaskStackSize = 8192;
constexpr uint32_t kHaWebSocketClientTaskStackSize = 8192;
constexpr uint32_t kHaWebSocketNetworkTimeoutMs = 10000;
constexpr uint32_t kHaWebSocketReconnectTimeoutMs = 5000;
constexpr uint32_t kHaWebSocketPingIntervalSeconds = 20;
constexpr uint32_t kHaStateNetworkReadyWaitMs = 30000;
constexpr size_t kHaWebSocketMaxMessageBytes = 65536;
constexpr EventBits_t kNetworkReadyBit = static_cast<EventBits_t>(1U << 0);
constexpr bool kWebLogSinkEnabled = ZM_WEB_LOG_SINK_ENABLED != 0;
constexpr size_t kWebLogCapacity = 192;
constexpr size_t kWebLogLineMax = 384;
constexpr uint32_t kWebLogSsePollMs = 250;
constexpr uint32_t kWebLogSseHeartbeatMs = 15000;
constexpr uint32_t kWebLogSseMaxDurationMs = 300000;
constexpr uint32_t kWebLogSseTaskStackSize = 6144;
constexpr uint32_t kWebLogSseMaxClients = 2;
constexpr int kHttpDesiredMaxOpenSockets = 8;
constexpr int kHttpdReservedSockets = 3;
constexpr uint32_t kHttpSupervisorTaskStackSize = 6144;
constexpr uint32_t kHttpRestartDelayMs = 5000;
constexpr int kUsbDeviceAddressListSize = 8;
constexpr size_t kH2ZigbeeCommandQueueLength = 8;
constexpr size_t kHaStateHttpMaxResponseBytes = 65536;
constexpr uint16_t kHttpMaxUriHandlers = 32;
constexpr uint16_t kHttpRegisteredRouteCount = 30;
static_assert(kHttpRegisteredRouteCount <= kHttpMaxUriHandlers,
              "HTTP route count exceeds ESP HTTP server max_uri_handlers");
constexpr uint16_t kZigbeePairingWindowSeconds =
    zigbee_mirror::ota_protocol::kZigbeePairDefaultWindowSeconds;
constexpr uint32_t kZigbeeAllChannelsMask = 0x07FFF800UL;
constexpr uint8_t kZigbeeDiagnosticScanDuration = 5;
constexpr uint8_t kHttpRecvTimeoutLimit = 3;
constexpr const char *kBridgeConfigNvsNamespace = "bridge_cfg";
constexpr const char *kBridgeConfigDeviceNameKey = "device_name";
constexpr const char *kBridgeConfigHaUrlKey = "ha_url";
constexpr const char *kBridgeConfigHaConnectAddressKey = "ha_connect";
constexpr const char *kBridgeConfigHaTokenKey = "ha_token";
constexpr const char *kBridgeConfigHaTlsModeKey = "ha_tls";
constexpr const char *kBridgeConfigHaWebSocketTlsModeKey = "ha_ws_tls";
constexpr const char *kBridgeConfigHaCaCertPemKey = "ha_ca_pem";
constexpr const char *kBridgeConfigHaSkipCnKey = "ha_skip_cn";
constexpr const char *kBridgeConfigSetupCompletedKey = "setup_complete";
constexpr const char *kBridgeConfigMappingsKey = "mappings";
constexpr const char *kUsbModeNvsNamespace = "p4_usb";
constexpr const char *kUsbModeNvsKey = "mode";
constexpr const char *kUsbModeDeviceSerialJtag = "device_serial_jtag";
constexpr const char *kUsbModeHostH2SerialJtag = "host_h2_serial_jtag";
constexpr const char *kH2LinkNvsNamespace = "h2_link";
constexpr const char *kH2LinkTransportNvsKey = "transport";
constexpr const char *kH2LinkTransportUartGpio = "uart_gpio";
constexpr const char *kH2LinkTransportUsbSerialJtag = "usb_serial_jtag";
constexpr const char *kNetworkConfigNvsNamespace = "network_cfg";
constexpr const char *kNetworkConfigModeKey = "mode";
constexpr const char *kNetworkConfigHostnameKey = "hostname";
constexpr const char *kNetworkConfigIpv4AddressKey = "ipv4";
constexpr const char *kNetworkConfigIpv4NetmaskKey = "netmask";
constexpr const char *kNetworkConfigIpv4GatewayKey = "gateway";
constexpr const char *kNetworkConfigDnsMainKey = "dns_main";
constexpr const char *kNetworkConfigDnsBackupKey = "dns_backup";
constexpr const char *kNetworkConfigDnsFallbackKey = "dns_fallback";
constexpr const char *kNetworkModeDhcp = "dhcp";
constexpr const char *kNetworkModeStatic = "static";
constexpr const char *kAuthNvsNamespace = "p4_auth";
constexpr const char *kUpdateNvsNamespace = "updates";
constexpr const char *kUpdateChannelNvsKey = "channel";
constexpr const char *kUpdateAutomaticNvsKey = "automatic";
constexpr const char *kUpdatePendingVersionNvsKey = "pending_ver";
constexpr const char *kUpdateLastInstalledVersionNvsKey = "installed_ver";
constexpr const char *kMqttConfigNvsNamespace = "mqtt_cfg";
constexpr const char *kMqttEnabledNvsKey = "enabled";
constexpr const char *kMqttHostNvsKey = "host";
constexpr const char *kMqttPortNvsKey = "port";
constexpr const char *kMqttTlsNvsKey = "tls";
constexpr const char *kMqttUsernameNvsKey = "username";
constexpr const char *kMqttPasswordNvsKey = "password";
constexpr const char *kMqttCaCertNvsKey = "ca_pem";
constexpr const char *kMqttSkipCnNvsKey = "skip_cn";
constexpr const char *kMqttDiscoveryPrefixNvsKey = "disc_prefix";
constexpr const char *kMqttBaseTopicNvsKey = "base_topic";
constexpr const char *kMqttHeartbeatNvsKey = "heartbeat";
constexpr const char *kUpdateStableManifestUrl =
    "https://blondak.github.io/ha-virtual-zigbee/updates/stable.json";
constexpr const char *kUpdateBetaManifestUrl =
    "https://blondak.github.io/ha-virtual-zigbee/updates/beta.json";
constexpr const char *kAuthSaltKey = "salt";
constexpr const char *kAuthHashKey = "hash";
constexpr const char *kAuthIterationsKey = "iterations";
constexpr const char *kAuthSessionCookieName = "zm_session";
constexpr const char *kAuthCsrfHeaderName = "X-CSRF-Token";
constexpr uint32_t kAuthPbkdf2Iterations = 32768;
constexpr size_t kAuthSaltBytes = 16;
constexpr size_t kAuthHashBytes = 32;
constexpr size_t kAuthSessionTokenBytes = 32;
constexpr size_t kAuthCsrfTokenBytes = 24;
constexpr size_t kAuthMaxSessions = 4;
constexpr size_t kAuthPasswordMinLength = 8;
constexpr size_t kAuthPasswordMaxLength = 128;
constexpr int64_t kAuthSessionMaxAgeUs = 24LL * 60LL * 60LL * 1000000LL;
constexpr uint32_t kAuthMaxFailedLogins = 5;
constexpr int64_t kAuthLoginLockoutUs = 30LL * 1000000LL;

struct AuthConfig {
    bool configured = false;
    std::string salt_hex;
    std::string hash_hex;
    uint32_t iterations = kAuthPbkdf2Iterations;
};

struct AuthSession {
    bool active = false;
    std::string token;
    std::string csrf_token;
    std::string cookie_header;
    int64_t expires_at_us = 0;
};

struct AuthSessionView {
    bool authenticated = false;
    std::string token;
    std::string csrf_token;
    int64_t expires_at_us = 0;
};

struct WebLogEntry {
    uint32_t sequence = 0;
    uint32_t uptime_ms = 0;
    char line[kWebLogLineMax] = {};
};

struct WebLogSnapshotEntry {
    uint32_t sequence = 0;
    uint32_t uptime_ms = 0;
    std::string line;
};

struct WebLogSseClient {
    httpd_req_t *request = nullptr;
    uint32_t since_sequence = 0;
};

#ifndef ZM_ETH_PHY_ADDR
#define ZM_ETH_PHY_ADDR 1
#endif

#ifndef ZM_ETH_PHY_RST_GPIO
#define ZM_ETH_PHY_RST_GPIO 51
#endif

#ifndef ZM_P4_USB_HOST_RUNTIME_ENABLED
#define ZM_P4_USB_HOST_RUNTIME_ENABLED 0
#endif

#ifndef ZM_ETH_MDC_GPIO
#define ZM_ETH_MDC_GPIO -1
#endif

#ifndef ZM_ETH_MDIO_GPIO
#define ZM_ETH_MDIO_GPIO -1
#endif

#ifndef ZM_ETH_RX_TASK_STACK_SIZE
#define ZM_ETH_RX_TASK_STACK_SIZE 4096
#endif

#ifndef ZM_H2_UART_PORT
#define ZM_H2_UART_PORT 1
#endif

#ifndef ZM_H2_UART_TX_GPIO
#define ZM_H2_UART_TX_GPIO 20
#endif

#ifndef ZM_H2_UART_RX_GPIO
#define ZM_H2_UART_RX_GPIO 21
#endif

#ifndef ZM_H2_UART_BAUD
#define ZM_H2_UART_BAUD 115200
#endif

#ifndef ZM_H2_UART_AUTOTUNE_PROBE_TIMEOUT_MS
#define ZM_H2_UART_AUTOTUNE_PROBE_TIMEOUT_MS 700
#endif

#ifndef ZM_H2_UART_ASYNC_READ_TIMEOUT_MS
#define ZM_H2_UART_ASYNC_READ_TIMEOUT_MS 20
#endif

#ifndef ZM_H2_UART_ASYNC_IDLE_DELAY_MS
#define ZM_H2_UART_ASYNC_IDLE_DELAY_MS 10
#endif

#ifndef ZM_H2_UART_STATUS_LOCK_TIMEOUT_MS
#define ZM_H2_UART_STATUS_LOCK_TIMEOUT_MS 1000
#endif

#ifndef ZM_H2_UART_RX_BUFFER_SIZE
#define ZM_H2_UART_RX_BUFFER_SIZE 2048
#endif

#ifndef ZM_H2_UART_TX_BUFFER_SIZE
#define ZM_H2_UART_TX_BUFFER_SIZE 2048
#endif

#ifndef ZM_H2_OTA_MAX_IMAGE_SIZE
#define ZM_H2_OTA_MAX_IMAGE_SIZE 0x140000
#endif

#ifndef ZM_H2_OTA_ACK_TIMEOUT_MS
#define ZM_H2_OTA_ACK_TIMEOUT_MS 10000
#endif

#ifndef ZM_H2_OTA_END_TIMEOUT_MS
#define ZM_H2_OTA_END_TIMEOUT_MS 30000
#endif

#ifndef ZM_H2_ENDPOINT_CONFIG_TIMEOUT_MS
#define ZM_H2_ENDPOINT_CONFIG_TIMEOUT_MS 5000
#endif

#ifndef ZM_H2_STATE_STALE_AFTER_MS
#define ZM_H2_STATE_STALE_AFTER_MS 30000
#endif

#ifndef ZM_P4_DEBUG_TASK_STACK_SIZE
#define ZM_P4_DEBUG_TASK_STACK_SIZE 4096
#endif

#ifndef ZM_H2_ENDPOINT_SYNC_TASK_STACK_SIZE
#define ZM_H2_ENDPOINT_SYNC_TASK_STACK_SIZE 6144
#endif

#ifndef ZM_P4_DEBUG_HEARTBEAT_MS
#define ZM_P4_DEBUG_HEARTBEAT_MS 5000
#endif

#ifndef ZM_HA_STATE_POLL_INTERVAL_MS
#define ZM_HA_STATE_POLL_INTERVAL_MS 3000
#endif

#ifndef ZM_HA_STATE_FALLBACK_POLL_INTERVAL_MS
#define ZM_HA_STATE_FALLBACK_POLL_INTERVAL_MS 30000
#endif

#ifndef ZM_FIRMWARE_NAME
#define ZM_FIRMWARE_NAME "zigbee-mirror-p4"
#endif

#ifndef ZM_FIRMWARE_BASE_VERSION
#define ZM_FIRMWARE_BASE_VERSION "0.1.0"
#endif

#ifndef ZM_FIRMWARE_VERSION
#define ZM_FIRMWARE_VERSION ZM_FIRMWARE_BASE_VERSION
#endif

#ifndef ZM_BUILD_DATE
#define ZM_BUILD_DATE "unknown"
#endif

#ifndef ZM_BUILD_TIME
#define ZM_BUILD_TIME "unknown"
#endif

#ifndef ZM_BUILD_TIMESTAMP
#define ZM_BUILD_TIMESTAMP "unknown"
#endif

#ifndef ZM_BUILD_COMPACT
#define ZM_BUILD_COMPACT "unknown"
#endif

struct NetworkConfig {
    std::string mode = kNetworkModeDhcp;
    std::string hostname;
    std::string ipv4_address;
    std::string ipv4_netmask;
    std::string ipv4_gateway;
    std::string dns_main;
    std::string dns_backup;
    std::string dns_fallback;
};

struct MqttConfig {
    bool enabled = false;
    std::string host;
    uint16_t port = 1883;
    bool tls = false;
    std::string username;
    std::string password;
    bool password_configured = false;
    std::string ca_cert_pem;
    bool ca_cert_configured = false;
    bool skip_cert_common_name_check = false;
    std::string discovery_prefix = "homeassistant";
    std::string base_topic;
    uint32_t heartbeat_seconds = kMqttDefaultHeartbeatSeconds;
};

struct MqttRuntimeSnapshot {
    bool connected = false;
    std::string state = "disabled";
    std::string last_error;
    uint32_t reconnect_count = 0;
    uint32_t publish_count = 0;
    int64_t connected_at_us = 0;
    int64_t last_publish_at_us = 0;
};

struct MqttRuntime {
    SemaphoreHandle_t lock = nullptr;
    esp_mqtt_client_handle_t client = nullptr;
    TaskHandle_t manager_task = nullptr;
    bool connected = false;
    bool restart_requested = false;
    bool publish_requested = false;
    bool discovery_requested = false;
    std::string state = "disabled";
    std::string last_error;
    uint32_t reconnect_count = 0;
    uint32_t publish_count = 0;
    int64_t connected_at_us = 0;
    int64_t last_publish_at_us = 0;
};

struct MqttClientStorage {
    MqttConfig config;
    std::string device_id;
    std::string client_id;
    std::string effective_base_topic;
    std::string availability_topic;
    std::string state_topic;
    std::string events_topic;
    std::string discovery_topic;
    std::string birth_topic;
};

struct H2TelemetrySnapshot {
    bool known = false;
    bool reachable = false;
    bool zigbee_joined = false;
    uint32_t active_endpoint_count = 0;
    std::string firmware_version;
    std::string last_error;
    int64_t updated_at_us = 0;
};

struct HaConfirmedEndpointState {
    bool valid = false;
    bool on = false;
    int64_t updated_at_us = 0;
};

struct EthernetRuntime {
    esp_netif_t *netif = nullptr;
    esp_eth_handle_t handle = nullptr;
    esp_eth_mac_t *mac = nullptr;
    esp_eth_phy_t *phy = nullptr;
    esp_eth_netif_glue_handle_t glue = nullptr;
    bool started = false;
    bool link_up = false;
    bool has_ipv4 = false;
    esp_ip4_addr_t ipv4_address = {};
    bool mac_configured = false;
    std::array<uint8_t, 6> mac_address = {};
    bool network_config_applied = false;
    NetworkConfig applied_network_config;
};

struct UsbModeDescriptor {
    const char *id;
    const char *label;
    bool requires_restart;
};

struct H2LinkTransportDescriptor {
    const char *id;
    const char *label;
    const char *description;
    const char *p4_usb_mode;
    bool requires_restart;
    bool firmware_flash_supported;
};

struct UsbRuntime {
    std::string active_mode = kUsbModeDeviceSerialJtag;
    bool host_installed = false;
    TaskHandle_t host_event_task = nullptr;
};

struct H2UartQueryDiagnostics {
    uint16_t sequence = 0;
    uint32_t baud = 0;
    uint32_t tx_bytes = 0;
    uint32_t rx_reads = 0;
    uint32_t rx_bytes = 0;
    uint32_t frames = 0;
    uint32_t matching_frames = 0;
    uint32_t ignored_frames = 0;
    uint32_t unexpected_frames = 0;
    uint32_t last_frame_type = 0;
    uint32_t last_frame_payload_bytes = 0;
    uint32_t last_unexpected_frame_type = 0;
    uint32_t last_unexpected_payload_bytes = 0;
    bool rx_matches_tx_prefix = false;
    std::string tx_hex;
    std::string rx_first_read_hex;
    uint32_t crc_errors = 0;
    uint32_t protocol_errors = 0;
    uint32_t parse_errors = 0;
};

struct H2UartRuntime {
    bool installed = false;
    esp_err_t last_error = ESP_OK;
    int active_baud = ZM_H2_UART_BAUD;
    SemaphoreHandle_t lock = nullptr;
    bool last_query_valid = false;
    bool last_query_reachable = false;
    std::string last_query_message;
    H2UartQueryDiagnostics last_query;
};

struct H2ZigbeeCommandEvent {
    uint16_t sequence = 0;
    uint8_t endpoint_id = 0;
    bool on = false;
};

struct H2ReportedEndpointState {
    bool valid = false;
    bool on = false;
    uint16_t sequence = 0;
    int64_t received_at_us = 0;
    zigbee_mirror::FrameType source = zigbee_mirror::FrameType::StateApplied;
};

struct H2EndpointSyncResult {
    bool attempted = false;
    bool skipped = false;
    bool ok = false;
    bool restart_required = false;
    bool restart_scheduled = false;
    uint16_t sequence = 0;
    uint16_t restart_sequence = 0;
    uint32_t mapping_count = 0;
    esp_err_t err = ESP_OK;
    esp_err_t restart_err = ESP_OK;
    zigbee_mirror::StatusCode status_code = zigbee_mirror::StatusCode::Error;
    std::string message;
    std::string restart_message;
};

struct HaHttpCapture {
    std::string body;
    size_t max_size = 0;
    bool overflow = false;
};

struct HaEntitiesStreamCapture {
    zigbee_mirror::EntityDomain filter_domain = zigbee_mirror::EntityDomain::Unknown;
    std::vector<zigbee_mirror::HaEntityInfo> *entities = nullptr;
    std::string object_json;
    std::string error;
    size_t source_bytes = 0;
    size_t parsed_objects = 0;
    size_t matched_objects = 0;
    bool array_started = false;
    bool complete = false;
    bool capturing_object = false;
    bool in_string = false;
    bool escape = false;
    bool failed = false;
    int object_depth = 0;
};

struct HaHttpResult {
    esp_err_t err = ESP_OK;
    int status = 0;
    std::string body;
    std::string message;
    std::string request_url;
    std::string host_header;
    std::string tls_common_name;
    std::string connect_host;
    int connect_port = 0;
    std::string addr_type;
    int socket_errno = 0;
    esp_err_t esp_tls_error = ESP_OK;
    int tls_code = 0;
    int tls_flags = 0;
    bool uses_connect_address = false;
};

struct HaEntitiesFetchResult {
    HaHttpResult http;
    std::vector<zigbee_mirror::HaEntityInfo> entities;
    size_t source_bytes = 0;
    size_t parsed_objects = 0;
    size_t matched_objects = 0;
};

struct HaStateFetchResult {
    HaHttpResult http;
    zigbee_mirror::HaState state;
    bool matched = false;
};

struct HaStateCacheEntry {
    uint8_t endpoint_id = 0;
    std::string entity_id;
    bool valid = false;
    bool on = false;
};

struct HaStateSyncContext {
    SemaphoreHandle_t lock = nullptr;
    zigbee_mirror::BridgeConfig config;
    zigbee_mirror::MirrorRegistry registry;
    std::vector<HaStateCacheEntry> cache;
    std::string ws_rx_buffer;
    bool ws_connected = false;
    bool ws_authenticated = false;
    bool ws_subscribed = false;
    bool ws_failed = false;
    bool initial_sync_requested = false;
    uint32_t ws_events = 0;
    uint32_t ws_reports = 0;
    uint32_t ws_parse_errors = 0;
    int64_t last_ws_message_us = 0;
    int64_t last_ws_event_us = 0;
};

enum class HaRuntimeState : uint8_t {
    NotConfigured,
    Configured,
    WaitingNetwork,
    Connecting,
    Connected,
    Disconnected,
    Error,
};

struct HaRuntimeStatus {
    HaRuntimeState state = HaRuntimeState::NotConfigured;
    bool ws_connected = false;
    bool ws_authenticated = false;
    bool ws_subscribed = false;
    uint32_t ws_events = 0;
    uint32_t ws_reports = 0;
    uint32_t ws_parse_errors = 0;
    uint32_t ws_errors = 0;
    int64_t updated_at_us = 0;
    int64_t connected_at_us = 0;
    int64_t last_ws_message_us = 0;
    int64_t last_ws_event_us = 0;
};

EthernetRuntime g_eth;
UsbRuntime g_usb;
H2UartRuntime g_h2_uart;
EventGroupHandle_t g_network_event_group = nullptr;
HaRuntimeStatus g_ha_runtime;
portMUX_TYPE g_ha_runtime_lock = portMUX_INITIALIZER_UNLOCKED;
std::array<WebLogEntry, kWebLogCapacity> g_web_log_entries;
portMUX_TYPE g_web_log_lock = portMUX_INITIALIZER_UNLOCKED;
size_t g_web_log_count = 0;
size_t g_web_log_next = 0;
uint32_t g_web_log_next_sequence = 1;
uint32_t g_web_log_sse_clients = 0;
vprintf_like_t g_original_log_vprintf = nullptr;
bool g_web_log_sink_installed = false;
QueueHandle_t g_h2_zigbee_command_queue = nullptr;
TaskHandle_t g_h2_uart_listener_task = nullptr;
TaskHandle_t g_h2_zigbee_command_dispatch_task = nullptr;
TaskHandle_t g_ha_state_monitor_task = nullptr;
std::array<H2ReportedEndpointState, 256> g_h2_reported_endpoint_states = {};
portMUX_TYPE g_h2_reported_endpoint_state_lock = portMUX_INITIALIZER_UNLOCKED;
httpd_handle_t g_http_server = nullptr;
TaskHandle_t g_http_supervisor_task = nullptr;
SemaphoreHandle_t g_auth_lock = nullptr;
std::array<AuthSession, kAuthMaxSessions> g_auth_sessions;
uint32_t g_auth_failed_login_count = 0;
int64_t g_auth_login_locked_until_us = 0;
MqttRuntime g_mqtt;
MqttClientStorage g_mqtt_client_storage;
SemaphoreHandle_t g_h2_telemetry_lock = nullptr;
H2TelemetrySnapshot g_h2_telemetry;
std::array<HaConfirmedEndpointState, 256> g_ha_confirmed_endpoint_states = {};
portMUX_TYPE g_ha_confirmed_endpoint_state_lock = portMUX_INITIALIZER_UNLOCKED;

void mqtt_request_publish();

constexpr int kH2UartBaudCandidates[] = {
    ZM_H2_UART_BAUD,
    460800,
    921600,
    230400,
    115200,
};

constexpr UsbModeDescriptor kUsbModes[] = {
    {kUsbModeDeviceSerialJtag, "USB Serial/JTAG device", true},
    {kUsbModeHostH2SerialJtag, "H2 USB host", true},
};

constexpr H2LinkTransportDescriptor kH2LinkTransports[] = {
    {kH2LinkTransportUartGpio,
     "Wiring / UART + GPIO",
     "P4 UART TX/RX runtime link; H2 BOOT/RESET are optional recovery lines.",
     kUsbModeDeviceSerialJtag,
     true,
     true},
    {kH2LinkTransportUsbSerialJtag,
     "USB-C / USB Serial-JTAG",
     "P4 USB host connected to H2 USB Serial/JTAG device.",
     kUsbModeHostH2SerialJtag,
     true,
     false},
};

uint32_t p4_uptime_ms()
{
    return static_cast<uint32_t>(esp_timer_get_time() / 1000ULL);
}

void set_network_ready_signal(bool ready)
{
    if (g_network_event_group == nullptr) {
        return;
    }
    if (ready) {
        xEventGroupSetBits(g_network_event_group, kNetworkReadyBit);
    } else {
        xEventGroupClearBits(g_network_event_group, kNetworkReadyBit);
    }
}

bool ethernet_ipv4_ready()
{
    if (!g_eth.started || !g_eth.link_up || g_eth.netif == nullptr) {
        return false;
    }

    esp_netif_ip_info_t ip_info = {};
    return esp_netif_get_ip_info(g_eth.netif, &ip_info) == ESP_OK && ip_info.ip.addr != 0;
}

const char *ethernet_ready_state()
{
    if (!g_eth.started) {
        return "stopped";
    }
    if (!g_eth.link_up) {
        return "link_down";
    }
    if (!ethernet_ipv4_ready()) {
        return "no_ipv4";
    }
    return "ready";
}

void clear_ethernet_ipv4_ready()
{
    g_eth.has_ipv4 = false;
    g_eth.ipv4_address.addr = 0;
    set_network_ready_signal(false);
}

void set_ethernet_ipv4_ready(const esp_ip4_addr_t &address)
{
    g_eth.has_ipv4 = address.addr != 0;
    g_eth.ipv4_address = address;
    set_network_ready_signal(g_eth.has_ipv4 && ethernet_ipv4_ready());
}

bool wait_for_ethernet_ipv4_ready(const char *source, uint32_t timeout_ms)
{
    if (ethernet_ipv4_ready()) {
        return true;
    }

    ESP_LOGI(kTag,
             "%s waiting for Ethernet IPv4 before connecting to HA",
             source == nullptr ? "network client" : source);

    if (g_network_event_group == nullptr) {
        vTaskDelay(pdMS_TO_TICKS(timeout_ms));
        return ethernet_ipv4_ready();
    }

    const EventBits_t bits = xEventGroupWaitBits(g_network_event_group,
                                                 kNetworkReadyBit,
                                                 pdFALSE,
                                                 pdTRUE,
                                                 pdMS_TO_TICKS(timeout_ms));
    const bool ready = (bits & kNetworkReadyBit) != 0 && ethernet_ipv4_ready();
    if (ready) {
        ESP_LOGI(kTag,
                 "%s Ethernet IPv4 ready",
                 source == nullptr ? "network client" : source);
    } else {
        ESP_LOGW(kTag,
                 "%s still waiting for Ethernet IPv4 after %lu ms",
                 source == nullptr ? "network client" : source,
                 static_cast<unsigned long>(timeout_ms));
    }
    return ready;
}

const char *ha_runtime_state_name(HaRuntimeState state)
{
    switch (state) {
    case HaRuntimeState::NotConfigured:
        return "not_configured";
    case HaRuntimeState::Configured:
        return "configured";
    case HaRuntimeState::WaitingNetwork:
        return "waiting_network";
    case HaRuntimeState::Connecting:
        return "connecting";
    case HaRuntimeState::Connected:
        return "connected";
    case HaRuntimeState::Disconnected:
        return "disconnected";
    case HaRuntimeState::Error:
        return "error";
    }
    return "unknown";
}

void ha_runtime_clear_ws_locked()
{
    g_ha_runtime.ws_connected = false;
    g_ha_runtime.ws_authenticated = false;
    g_ha_runtime.ws_subscribed = false;
}

void ha_runtime_set_state(HaRuntimeState state)
{
    const int64_t now_us = esp_timer_get_time();
    portENTER_CRITICAL(&g_ha_runtime_lock);
    g_ha_runtime.state = state;
    if (state != HaRuntimeState::Connecting && state != HaRuntimeState::Connected) {
        ha_runtime_clear_ws_locked();
    }
    if (state != HaRuntimeState::Connected) {
        g_ha_runtime.connected_at_us = 0;
    }
    g_ha_runtime.updated_at_us = now_us;
    portEXIT_CRITICAL(&g_ha_runtime_lock);
    mqtt_request_publish();
}

void ha_runtime_set_ws_connected(bool connected)
{
    const int64_t now_us = esp_timer_get_time();
    portENTER_CRITICAL(&g_ha_runtime_lock);
    g_ha_runtime.ws_connected = connected;
    if (connected) {
        g_ha_runtime.state = HaRuntimeState::Connecting;
        g_ha_runtime.ws_authenticated = false;
        g_ha_runtime.ws_subscribed = false;
    } else {
        ha_runtime_clear_ws_locked();
        if (g_ha_runtime.state == HaRuntimeState::Connecting ||
            g_ha_runtime.state == HaRuntimeState::Connected) {
            g_ha_runtime.state = HaRuntimeState::Disconnected;
        }
        g_ha_runtime.connected_at_us = 0;
    }
    g_ha_runtime.updated_at_us = now_us;
    portEXIT_CRITICAL(&g_ha_runtime_lock);
    mqtt_request_publish();
}

void ha_runtime_set_ws_authenticated(bool authenticated)
{
    const int64_t now_us = esp_timer_get_time();
    portENTER_CRITICAL(&g_ha_runtime_lock);
    g_ha_runtime.ws_authenticated = authenticated;
    if (!authenticated) {
        g_ha_runtime.ws_subscribed = false;
        g_ha_runtime.state = HaRuntimeState::Error;
        g_ha_runtime.connected_at_us = 0;
    }
    g_ha_runtime.updated_at_us = now_us;
    portEXIT_CRITICAL(&g_ha_runtime_lock);
    mqtt_request_publish();
}

void ha_runtime_set_ws_subscribed(bool subscribed)
{
    const int64_t now_us = esp_timer_get_time();
    portENTER_CRITICAL(&g_ha_runtime_lock);
    g_ha_runtime.ws_subscribed = subscribed;
    if (subscribed && g_ha_runtime.ws_connected && g_ha_runtime.ws_authenticated) {
        g_ha_runtime.state = HaRuntimeState::Connected;
        g_ha_runtime.connected_at_us = now_us;
    } else if (!subscribed) {
        g_ha_runtime.state = HaRuntimeState::Error;
        g_ha_runtime.connected_at_us = 0;
    }
    g_ha_runtime.updated_at_us = now_us;
    portEXIT_CRITICAL(&g_ha_runtime_lock);
    mqtt_request_publish();
}

void ha_runtime_mark_error()
{
    const int64_t now_us = esp_timer_get_time();
    portENTER_CRITICAL(&g_ha_runtime_lock);
    g_ha_runtime.state = HaRuntimeState::Error;
    ++g_ha_runtime.ws_errors;
    g_ha_runtime.connected_at_us = 0;
    g_ha_runtime.updated_at_us = now_us;
    portEXIT_CRITICAL(&g_ha_runtime_lock);
    mqtt_request_publish();
}

void ha_runtime_record_ws_message()
{
    const int64_t now_us = esp_timer_get_time();
    portENTER_CRITICAL(&g_ha_runtime_lock);
    g_ha_runtime.last_ws_message_us = now_us;
    g_ha_runtime.updated_at_us = now_us;
    portEXIT_CRITICAL(&g_ha_runtime_lock);
}

void ha_runtime_record_ws_event(bool report_sent)
{
    const int64_t now_us = esp_timer_get_time();
    portENTER_CRITICAL(&g_ha_runtime_lock);
    ++g_ha_runtime.ws_events;
    if (report_sent) {
        ++g_ha_runtime.ws_reports;
    }
    g_ha_runtime.last_ws_event_us = now_us;
    g_ha_runtime.updated_at_us = now_us;
    portEXIT_CRITICAL(&g_ha_runtime_lock);
}

void ha_runtime_record_parse_error()
{
    const int64_t now_us = esp_timer_get_time();
    portENTER_CRITICAL(&g_ha_runtime_lock);
    ++g_ha_runtime.ws_parse_errors;
    g_ha_runtime.updated_at_us = now_us;
    portEXIT_CRITICAL(&g_ha_runtime_lock);
}

HaRuntimeStatus ha_runtime_snapshot()
{
    HaRuntimeStatus snapshot;
    portENTER_CRITICAL(&g_ha_runtime_lock);
    snapshot = g_ha_runtime;
    portEXIT_CRITICAL(&g_ha_runtime_lock);
    return snapshot;
}

void update_h2_telemetry(const zigbee_mirror::ota_protocol::InfoPayload *info,
                         const std::string &error = {},
                         bool notify_mqtt = true)
{
    if (g_h2_telemetry_lock == nullptr) {
        return;
    }
    if (xSemaphoreTake(g_h2_telemetry_lock, pdMS_TO_TICKS(100)) != pdTRUE) {
        return;
    }
    g_h2_telemetry.known = true;
    g_h2_telemetry.reachable = info != nullptr;
    g_h2_telemetry.updated_at_us = esp_timer_get_time();
    g_h2_telemetry.last_error = error;
    if (info != nullptr) {
        g_h2_telemetry.zigbee_joined = info->zigbee_joined;
        g_h2_telemetry.active_endpoint_count = static_cast<uint32_t>(
            info->zigbee_active_endpoints.empty()
                ? (info->zigbee_endpoint_id == 0 ? 0 : 1)
                : info->zigbee_active_endpoints.size());
        g_h2_telemetry.firmware_version = info->firmware_version;
    } else {
        g_h2_telemetry.zigbee_joined = false;
        g_h2_telemetry.active_endpoint_count = 0;
    }
    xSemaphoreGive(g_h2_telemetry_lock);
    if (notify_mqtt) {
        mqtt_request_publish();
    }
}

H2TelemetrySnapshot h2_telemetry_snapshot()
{
    H2TelemetrySnapshot snapshot;
    if (g_h2_telemetry_lock != nullptr &&
        xSemaphoreTake(g_h2_telemetry_lock, pdMS_TO_TICKS(100)) == pdTRUE) {
        snapshot = g_h2_telemetry;
        xSemaphoreGive(g_h2_telemetry_lock);
    }
    return snapshot;
}

void record_ha_confirmed_endpoint_state(uint8_t endpoint_id, bool on)
{
    portENTER_CRITICAL(&g_ha_confirmed_endpoint_state_lock);
    HaConfirmedEndpointState &state = g_ha_confirmed_endpoint_states[endpoint_id];
    state.valid = true;
    state.on = on;
    state.updated_at_us = esp_timer_get_time();
    portEXIT_CRITICAL(&g_ha_confirmed_endpoint_state_lock);
    mqtt_request_publish();
}

HaConfirmedEndpointState ha_confirmed_endpoint_state_snapshot(uint8_t endpoint_id)
{
    portENTER_CRITICAL(&g_ha_confirmed_endpoint_state_lock);
    const HaConfirmedEndpointState state = g_ha_confirmed_endpoint_states[endpoint_id];
    portEXIT_CRITICAL(&g_ha_confirmed_endpoint_state_lock);
    return state;
}

void clear_ha_confirmed_endpoint_states()
{
    portENTER_CRITICAL(&g_ha_confirmed_endpoint_state_lock);
    for (HaConfirmedEndpointState &state : g_ha_confirmed_endpoint_states) {
        state.valid = false;
    }
    portEXIT_CRITICAL(&g_ha_confirmed_endpoint_state_lock);
    mqtt_request_publish();
}

void web_log_append(const char *line)
{
    if (line == nullptr || line[0] == '\0') {
        return;
    }

    char buffer[kWebLogLineMax] = {};
    std::strncpy(buffer, line, sizeof(buffer) - 1);
    size_t length = std::strlen(buffer);
    while (length > 0 && (buffer[length - 1] == '\n' || buffer[length - 1] == '\r')) {
        buffer[length - 1] = '\0';
        --length;
    }
    if (length == 0) {
        return;
    }

    const uint32_t uptime_ms = p4_uptime_ms();
    portENTER_CRITICAL(&g_web_log_lock);
    WebLogEntry &entry = g_web_log_entries[g_web_log_next];
    entry.sequence = g_web_log_next_sequence++;
    entry.uptime_ms = uptime_ms;
    std::strncpy(entry.line, buffer, sizeof(entry.line) - 1);
    entry.line[sizeof(entry.line) - 1] = '\0';
    g_web_log_next = (g_web_log_next + 1) % g_web_log_entries.size();
    if (g_web_log_count < g_web_log_entries.size()) {
        ++g_web_log_count;
    }
    portEXIT_CRITICAL(&g_web_log_lock);
}

int web_log_vprintf(const char *format, va_list args)
{
    va_list print_args;
    va_list capture_args;
    va_copy(print_args, args);
    va_copy(capture_args, args);

    const int result = g_original_log_vprintf != nullptr
                           ? g_original_log_vprintf(format, print_args)
                           : vprintf(format, print_args);
    va_end(print_args);

    char line[kWebLogLineMax] = {};
    std::vsnprintf(line, sizeof(line), format, capture_args);
    va_end(capture_args);
    web_log_append(line);

    return result;
}

void install_web_log_sink()
{
    if (g_web_log_sink_installed) {
        return;
    }
    g_original_log_vprintf = esp_log_set_vprintf(web_log_vprintf);
    g_web_log_sink_installed = true;
}

std::vector<WebLogSnapshotEntry> web_log_snapshot(uint32_t since_sequence, size_t limit, uint32_t *last_sequence)
{
    limit = std::min(limit, g_web_log_entries.size());
    std::vector<WebLogEntry> copied;
    copied.reserve(limit);

    portENTER_CRITICAL(&g_web_log_lock);
    const uint32_t newest_sequence = g_web_log_next_sequence > 0 ? g_web_log_next_sequence - 1 : 0;
    if (last_sequence != nullptr) {
        *last_sequence = newest_sequence;
    }
    const size_t count = g_web_log_count;
    const size_t oldest = count == g_web_log_entries.size() ? g_web_log_next : 0;
    for (size_t i = 0; i < count; ++i) {
        const WebLogEntry &entry = g_web_log_entries[(oldest + i) % g_web_log_entries.size()];
        if (entry.sequence <= since_sequence) {
            continue;
        }
        if (limit == 0) {
            continue;
        }
        if (copied.size() == limit) {
            copied.erase(copied.begin());
        }
        copied.push_back(entry);
    }
    portEXIT_CRITICAL(&g_web_log_lock);

    std::vector<WebLogSnapshotEntry> entries;
    entries.reserve(copied.size());
    for (const WebLogEntry &entry : copied) {
        entries.push_back({entry.sequence, entry.uptime_ms, entry.line});
    }
    return entries;
}

bool web_log_sse_acquire_client()
{
    bool acquired = false;
    portENTER_CRITICAL(&g_web_log_lock);
    if (g_web_log_sse_clients < kWebLogSseMaxClients) {
        ++g_web_log_sse_clients;
        acquired = true;
    }
    portEXIT_CRITICAL(&g_web_log_lock);
    return acquired;
}

void web_log_sse_release_client()
{
    portENTER_CRITICAL(&g_web_log_lock);
    if (g_web_log_sse_clients > 0) {
        --g_web_log_sse_clients;
    }
    portEXIT_CRITICAL(&g_web_log_lock);
}

std::string web_log_entry_json(const WebLogSnapshotEntry &entry)
{
    std::string body;
    body.reserve(entry.line.size() + 96);
    body += "{\"sequence\":";
    body += std::to_string(entry.sequence);
    body += ",\"uptimeMs\":";
    body += std::to_string(entry.uptime_ms);
    body += ",\"line\":\"";
    body += zigbee_mirror::json_escape(entry.line);
    body += "\"}";
    return body;
}

std::string web_log_sse_event(const char *event_name, const std::string &data, uint32_t id = 0)
{
    std::string body;
    body.reserve(data.size() + 48);
    if (id != 0) {
        body += "id: ";
        body += std::to_string(id);
        body += "\n";
    }
    if (event_name != nullptr && event_name[0] != '\0') {
        body += "event: ";
        body += event_name;
        body += "\n";
    }
    body += "data: ";
    body += data;
    body += "\n\n";
    return body;
}

bool usb_host_runtime_enabled()
{
    return ZM_P4_USB_HOST_RUNTIME_ENABLED != 0;
}

bool is_supported_usb_mode(const std::string &mode)
{
    for (const UsbModeDescriptor &descriptor : kUsbModes) {
        if (mode == descriptor.id) {
            if (mode == kUsbModeHostH2SerialJtag && !usb_host_runtime_enabled()) {
                return false;
            }
            return true;
        }
    }

    return false;
}

bool h2_link_transport_available(const H2LinkTransportDescriptor &descriptor)
{
    return descriptor.p4_usb_mode != kUsbModeHostH2SerialJtag || usb_host_runtime_enabled();
}

const H2LinkTransportDescriptor *find_h2_link_transport(const std::string &transport)
{
    for (const H2LinkTransportDescriptor &descriptor : kH2LinkTransports) {
        if (transport == descriptor.id && h2_link_transport_available(descriptor)) {
            return &descriptor;
        }
    }

    return nullptr;
}

bool is_supported_h2_link_transport(const std::string &transport)
{
    return find_h2_link_transport(transport) != nullptr;
}

std::string supported_usb_modes_to_json()
{
    std::string json = "[";
    for (size_t i = 0; i < sizeof(kUsbModes) / sizeof(kUsbModes[0]); ++i) {
        const UsbModeDescriptor &descriptor = kUsbModes[i];
        if (descriptor.id == kUsbModeHostH2SerialJtag && !usb_host_runtime_enabled()) {
            continue;
        }
        if (json != "[") {
            json += ",";
        }

        json += "{\"id\":\"";
        json += zigbee_mirror::json_escape(descriptor.id);
        json += "\",\"label\":\"";
        json += zigbee_mirror::json_escape(descriptor.label);
        json += "\",\"requiresRestart\":";
        json += descriptor.requires_restart ? "true" : "false";
        json += "}";
    }
    json += "]";
    return json;
}

std::string supported_h2_link_transports_to_json()
{
    std::string json = "[";
    for (size_t i = 0; i < sizeof(kH2LinkTransports) / sizeof(kH2LinkTransports[0]); ++i) {
        const H2LinkTransportDescriptor &descriptor = kH2LinkTransports[i];
        if (!h2_link_transport_available(descriptor)) {
            continue;
        }
        if (json != "[") {
            json += ",";
        }

        json += "{\"id\":\"";
        json += zigbee_mirror::json_escape(descriptor.id);
        json += "\",\"label\":\"";
        json += zigbee_mirror::json_escape(descriptor.label);
        json += "\",\"description\":\"";
        json += zigbee_mirror::json_escape(descriptor.description);
        json += "\",\"p4UsbMode\":\"";
        json += zigbee_mirror::json_escape(descriptor.p4_usb_mode);
        json += "\",\"requiresRestart\":";
        json += descriptor.requires_restart ? "true" : "false";
        json += ",\"firmwareFlashSupported\":";
        json += descriptor.firmware_flash_supported ? "true" : "false";
        json += "}";
    }
    json += "]";
    return json;
}

std::string read_nvs_string(const char *ns, const char *key, const std::string &fallback = {}, bool *found = nullptr)
{
    if (found != nullptr) {
        *found = false;
    }

    nvs_handle_t handle = 0;
    esp_err_t err = nvs_open(ns, NVS_READONLY, &handle);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        return fallback;
    }
    if (err != ESP_OK) {
        ESP_LOGW(kTag, "failed to open NVS namespace %s: %s", ns, esp_err_to_name(err));
        return fallback;
    }

    size_t value_len = 0;
    err = nvs_get_str(handle, key, nullptr, &value_len);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        nvs_close(handle);
        return fallback;
    }
    if (err != ESP_OK || value_len == 0) {
        ESP_LOGW(kTag, "failed to read NVS key %s/%s: %s", ns, key, esp_err_to_name(err));
        nvs_close(handle);
        return fallback;
    }

    std::vector<char> value(value_len);
    err = nvs_get_str(handle, key, value.data(), &value_len);
    nvs_close(handle);
    if (err != ESP_OK) {
        ESP_LOGW(kTag, "failed to load NVS key %s/%s: %s", ns, key, esp_err_to_name(err));
        return fallback;
    }

    if (found != nullptr) {
        *found = true;
    }
    return std::string(value.data());
}

bool read_nvs_bool(const char *ns, const char *key, bool fallback = false)
{
    nvs_handle_t handle = 0;
    esp_err_t err = nvs_open(ns, NVS_READONLY, &handle);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        return fallback;
    }
    if (err != ESP_OK) {
        ESP_LOGW(kTag, "failed to open NVS namespace %s: %s", ns, esp_err_to_name(err));
        return fallback;
    }

    uint8_t value = fallback ? 1 : 0;
    err = nvs_get_u8(handle, key, &value);
    nvs_close(handle);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        return fallback;
    }
    if (err != ESP_OK) {
        ESP_LOGW(kTag, "failed to read NVS key %s/%s: %s", ns, key, esp_err_to_name(err));
        return fallback;
    }

    return value != 0;
}

esp_err_t save_bridge_config(const zigbee_mirror::BridgeConfig &config)
{
    const std::string validation_error = zigbee_mirror::validate_mappings(config.mappings);
    if (!validation_error.empty()) {
        ESP_LOGW(kTag, "refusing to save invalid bridge config: %s", validation_error.c_str());
        return ESP_ERR_INVALID_ARG;
    }

    nvs_handle_t handle = 0;
    esp_err_t err = nvs_open(kBridgeConfigNvsNamespace, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "failed to open bridge config NVS namespace: %s", esp_err_to_name(err));
        return err;
    }

    err = nvs_set_str(handle, kBridgeConfigDeviceNameKey, config.device_name.c_str());
    if (err == ESP_OK) {
        err = nvs_set_str(handle, kBridgeConfigHaUrlKey, config.home_assistant.url.c_str());
    }
    if (err == ESP_OK) {
        if (!config.home_assistant.connect_address.empty()) {
            err = nvs_set_str(handle,
                              kBridgeConfigHaConnectAddressKey,
                              config.home_assistant.connect_address.c_str());
        } else {
            err = nvs_erase_key(handle, kBridgeConfigHaConnectAddressKey);
            if (err == ESP_ERR_NVS_NOT_FOUND) {
                err = ESP_OK;
            }
        }
    }
    if (err == ESP_OK) {
        if (!config.home_assistant.token.empty()) {
            err = nvs_set_str(handle, kBridgeConfigHaTokenKey, config.home_assistant.token.c_str());
        } else {
            err = nvs_erase_key(handle, kBridgeConfigHaTokenKey);
            if (err == ESP_ERR_NVS_NOT_FOUND) {
                err = ESP_OK;
            }
        }
    }
    if (err == ESP_OK) {
        const std::string tls_mode = config.home_assistant.tls_mode.empty() ? "system" : config.home_assistant.tls_mode;
        err = nvs_set_str(handle, kBridgeConfigHaTlsModeKey, tls_mode.c_str());
    }
    if (err == ESP_OK) {
        const std::string websocket_tls_mode = config.home_assistant.websocket_tls_mode.empty()
                                                   ? "inherit"
                                                   : config.home_assistant.websocket_tls_mode;
        err = nvs_set_str(handle, kBridgeConfigHaWebSocketTlsModeKey, websocket_tls_mode.c_str());
    }
    if (err == ESP_OK) {
        if (!config.home_assistant.ca_cert_pem.empty()) {
            err = nvs_set_str(handle, kBridgeConfigHaCaCertPemKey, config.home_assistant.ca_cert_pem.c_str());
        } else {
            err = nvs_erase_key(handle, kBridgeConfigHaCaCertPemKey);
            if (err == ESP_ERR_NVS_NOT_FOUND) {
                err = ESP_OK;
            }
        }
    }
    if (err == ESP_OK) {
        err = nvs_set_u8(handle,
                         kBridgeConfigHaSkipCnKey,
                         config.home_assistant.skip_cert_common_name_check ? 1 : 0);
    }
    if (err == ESP_OK) {
        err = nvs_set_u8(handle,
                         kBridgeConfigSetupCompletedKey,
                         config.setup_completed ? 1 : 0);
    }
    if (err == ESP_OK) {
        const std::string mappings_json = zigbee_mirror::mappings_to_json(config.mappings);
        err = nvs_set_str(handle, kBridgeConfigMappingsKey, mappings_json.c_str());
    }
    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }
    nvs_close(handle);

    if (err != ESP_OK) {
        ESP_LOGE(kTag, "failed to save bridge config: %s", esp_err_to_name(err));
    }
    return err;
}

zigbee_mirror::BridgeConfig read_bridge_config()
{
    zigbee_mirror::BridgeConfig config;
    config.device_name = read_nvs_string(kBridgeConfigNvsNamespace,
                                         kBridgeConfigDeviceNameKey,
                                         config.device_name);
    if (config.device_name.empty()) {
        config.device_name = "Zigbee Mirror";
    }

    config.home_assistant.url = read_nvs_string(kBridgeConfigNvsNamespace, kBridgeConfigHaUrlKey);
    config.home_assistant.connect_address = read_nvs_string(kBridgeConfigNvsNamespace,
                                                            kBridgeConfigHaConnectAddressKey);

    bool token_found = false;
    config.home_assistant.token = read_nvs_string(kBridgeConfigNvsNamespace, kBridgeConfigHaTokenKey, {}, &token_found);
    config.home_assistant.token_configured = token_found && !config.home_assistant.token.empty();

    config.home_assistant.tls_mode = read_nvs_string(kBridgeConfigNvsNamespace,
                                                     kBridgeConfigHaTlsModeKey,
                                                     "system");
    if (config.home_assistant.tls_mode != "system" &&
        config.home_assistant.tls_mode != "custom_ca" &&
        config.home_assistant.tls_mode != "insecure") {
        ESP_LOGW(kTag, "stored Home Assistant TLS mode is invalid and was reset");
        config.home_assistant.tls_mode = "system";
    }
    config.home_assistant.websocket_tls_mode = read_nvs_string(kBridgeConfigNvsNamespace,
                                                               kBridgeConfigHaWebSocketTlsModeKey,
                                                               "inherit");
    if (config.home_assistant.websocket_tls_mode != "inherit" &&
        config.home_assistant.websocket_tls_mode != "system" &&
        config.home_assistant.websocket_tls_mode != "custom_ca" &&
        config.home_assistant.websocket_tls_mode != "insecure") {
        ESP_LOGW(kTag, "stored Home Assistant WebSocket TLS mode is invalid and was reset");
        config.home_assistant.websocket_tls_mode = "inherit";
    }

    bool ca_cert_found = false;
    config.home_assistant.ca_cert_pem = read_nvs_string(kBridgeConfigNvsNamespace,
                                                        kBridgeConfigHaCaCertPemKey,
                                                        {},
                                                        &ca_cert_found);
    config.home_assistant.ca_cert_configured = ca_cert_found && !config.home_assistant.ca_cert_pem.empty();
    config.home_assistant.skip_cert_common_name_check = read_nvs_bool(kBridgeConfigNvsNamespace,
                                                                      kBridgeConfigHaSkipCnKey,
                                                                      false);
    config.setup_completed = read_nvs_bool(kBridgeConfigNvsNamespace,
                                           kBridgeConfigSetupCompletedKey,
                                           false);

    bool mappings_found = false;
    const std::string mappings_json = read_nvs_string(kBridgeConfigNvsNamespace,
                                                      kBridgeConfigMappingsKey,
                                                      {},
                                                      &mappings_found);
    if (mappings_found && !mappings_json.empty()) {
        std::string error;
        std::vector<zigbee_mirror::Mapping> mappings;
        if (zigbee_mirror::parse_mappings_json(mappings_json, &mappings, &error)) {
            config.mappings = std::move(mappings);
        } else {
            ESP_LOGW(kTag, "stored mappings are invalid and were ignored: %s", error.c_str());
        }
    }

    return config;
}

bool ha_config_ready(const zigbee_mirror::BridgeConfig &config)
{
    return !config.home_assistant.url.empty() && !config.home_assistant.token.empty();
}

std::string bridge_config_response_json(const zigbee_mirror::BridgeConfig &config)
{
    return std::string("{\"setupRequired\":") +
           (zigbee_mirror::setup_required(config) ? "true" : "false") +
           ",\"config\":" + zigbee_mirror::config_to_redacted_json(config) + "}";
}

std::string h2_endpoint_sync_result_to_json(const H2EndpointSyncResult &sync)
{
    return std::string("{\"attempted\":") + (sync.attempted ? "true" : "false") +
           ",\"skipped\":" + (sync.skipped ? "true" : "false") +
           ",\"ok\":" + (sync.ok ? "true" : "false") +
           ",\"restartRequired\":" + (sync.restart_required ? "true" : "false") +
           ",\"restartScheduled\":" + (sync.restart_scheduled ? "true" : "false") +
           ",\"sequence\":" + std::to_string(sync.sequence) +
           ",\"restartSequence\":" + std::to_string(sync.restart_sequence) +
           ",\"mappingCount\":" + std::to_string(sync.mapping_count) +
           ",\"statusCode\":" + std::to_string(static_cast<unsigned>(sync.status_code)) +
           ",\"err\":\"" + esp_err_to_name(sync.err) +
           "\",\"restartErr\":\"" + esp_err_to_name(sync.restart_err) +
           "\",\"message\":\"" + zigbee_mirror::json_escape(sync.message) +
           "\",\"restartMessage\":\"" + zigbee_mirror::json_escape(sync.restart_message) + "\"}";
}

std::string mappings_response_json(const std::vector<zigbee_mirror::Mapping> &mappings,
                                   const H2EndpointSyncResult *sync = nullptr)
{
    const std::string validation_error = zigbee_mirror::validate_mappings(mappings);
    std::string body = std::string("{\"mappings\":") + zigbee_mirror::mappings_to_json(mappings) +
                       ",\"validation\":{\"ok\":" + (validation_error.empty() ? "true" : "false") +
                       ",\"message\":\"" + zigbee_mirror::json_escape(validation_error) + "\"}";
    if (sync != nullptr) {
        body += ",\"h2Sync\":";
        body += h2_endpoint_sync_result_to_json(*sync);
    }
    body += "}";
    return body;
}

std::string trim_trailing_slashes(std::string value)
{
    while (!value.empty() && value.back() == '/') {
        value.pop_back();
    }
    return value;
}

bool starts_with(std::string_view value, std::string_view prefix)
{
    return value.size() >= prefix.size() && value.substr(0, prefix.size()) == prefix;
}

bool is_https_url(const std::string &url)
{
    return starts_with(url, "https://") || starts_with(url, "HTTPS://");
}

bool is_wss_url(const std::string &url)
{
    return starts_with(url, "wss://") || starts_with(url, "WSS://");
}

bool is_http_or_https_url(const std::string &url)
{
    return is_https_url(url) || starts_with(url, "http://") || starts_with(url, "HTTP://");
}

std::string http_url_to_websocket_url(const std::string &url)
{
    if (is_https_url(url)) {
        return "wss://" + url.substr(8);
    }
    if (starts_with(url, "http://") || starts_with(url, "HTTP://")) {
        return "ws://" + url.substr(7);
    }
    return {};
}

std::string ha_api_url(const std::string &base_url, const char *path)
{
    std::string url = trim_trailing_slashes(base_url);
    if (path == nullptr || path[0] == '\0') {
        return url;
    }
    if (path[0] != '/') {
        url += "/";
    }
    url += path;
    return url;
}

std::string trim_ascii(std::string_view value)
{
    size_t begin = 0;
    while (begin < value.size() &&
           (value[begin] == ' ' || value[begin] == '\t' || value[begin] == '\r' || value[begin] == '\n')) {
        ++begin;
    }

    size_t end = value.size();
    while (end > begin &&
           (value[end - 1] == ' ' || value[end - 1] == '\t' || value[end - 1] == '\r' || value[end - 1] == '\n')) {
        --end;
    }

    return std::string(value.substr(begin, end - begin));
}

struct ParsedHttpUrl {
    std::string scheme;
    std::string authority;
    std::string host;
    std::string port;
    std::string rest;
    bool has_port = false;
    bool valid = false;
};

ParsedHttpUrl parse_http_url(const std::string &url)
{
    ParsedHttpUrl parsed;
    const size_t scheme_end = url.find("://");
    if (scheme_end == std::string::npos || scheme_end == 0) {
        return parsed;
    }

    const size_t authority_start = scheme_end + 3;
    const size_t rest_start = url.find_first_of("/?#", authority_start);
    std::string authority = rest_start == std::string::npos
                                ? url.substr(authority_start)
                                : url.substr(authority_start, rest_start - authority_start);
    if (authority.empty()) {
        return parsed;
    }

    const size_t userinfo_end = authority.rfind('@');
    if (userinfo_end != std::string::npos) {
        authority = authority.substr(userinfo_end + 1);
    }
    if (authority.empty()) {
        return parsed;
    }

    std::string host;
    std::string port;
    bool has_port = false;
    if (authority.front() == '[') {
        const size_t host_end = authority.find(']');
        if (host_end == std::string::npos || host_end == 1) {
            return parsed;
        }
        host = authority.substr(1, host_end - 1);
        if (host_end + 1 < authority.size()) {
            if (authority[host_end + 1] != ':' || host_end + 2 >= authority.size()) {
                return parsed;
            }
            has_port = true;
            port = authority.substr(host_end + 2);
        }
    } else {
        const size_t first_colon = authority.find(':');
        const size_t last_colon = authority.rfind(':');
        if (first_colon != std::string::npos && first_colon == last_colon) {
            if (first_colon == 0 || first_colon + 1 >= authority.size()) {
                return parsed;
            }
            host = authority.substr(0, first_colon);
            has_port = true;
            port = authority.substr(first_colon + 1);
        } else {
            host = authority;
        }
    }

    if (host.empty()) {
        return parsed;
    }

    parsed.scheme = url.substr(0, scheme_end);
    parsed.authority = authority;
    parsed.host = host;
    parsed.port = port;
    parsed.rest = rest_start == std::string::npos ? std::string() : url.substr(rest_start);
    parsed.has_port = has_port;
    parsed.valid = true;
    return parsed;
}

bool valid_port_string(const std::string &port)
{
    if (port.empty() || port.size() > 5) {
        return false;
    }

    unsigned value = 0;
    for (char ch : port) {
        if (ch < '0' || ch > '9') {
            return false;
        }
        value = value * 10 + static_cast<unsigned>(ch - '0');
    }
    return value > 0 && value <= 65535;
}

int parse_port_string(const std::string &port)
{
    if (!valid_port_string(port)) {
        return 0;
    }

    int value = 0;
    for (char ch : port) {
        value = value * 10 + static_cast<int>(ch - '0');
    }
    return value;
}

int default_port_for_scheme(const std::string &scheme)
{
    return is_https_url(scheme + "://") ? 443 : 80;
}

int effective_port_for_url(const ParsedHttpUrl &parsed)
{
    if (parsed.has_port) {
        return parse_port_string(parsed.port);
    }
    return default_port_for_scheme(parsed.scheme);
}

bool looks_like_ipv4_literal(const std::string &host)
{
    if (host.empty()) {
        return false;
    }

    int dots = 0;
    int part = 0;
    int digits = 0;
    for (char ch : host) {
        if (ch == '.') {
            if (digits == 0 || part > 255) {
                return false;
            }
            ++dots;
            part = 0;
            digits = 0;
            continue;
        }
        if (ch < '0' || ch > '9' || digits >= 3) {
            return false;
        }
        part = part * 10 + static_cast<int>(ch - '0');
        ++digits;
    }

    return dots == 3 && digits > 0 && part <= 255;
}

esp_http_client_addr_type_t http_addr_type_for_host(const std::string &host)
{
    if (looks_like_ipv4_literal(host)) {
        return HTTP_ADDR_TYPE_INET;
    }
    if (host.find(':') != std::string::npos) {
        return HTTP_ADDR_TYPE_INET6;
    }
    return HTTP_ADDR_TYPE_UNSPEC;
}

const char *http_addr_type_label(esp_http_client_addr_type_t addr_type)
{
    switch (addr_type) {
    case HTTP_ADDR_TYPE_INET:
        return "inet";
    case HTTP_ADDR_TYPE_INET6:
        return "inet6";
    default:
        return "unspec";
    }
}

std::string bracket_ipv6_host_if_needed(const std::string &host)
{
    if (host.find(':') == std::string::npos) {
        return host;
    }
    return "[" + host + "]";
}

std::string connect_authority_for(const std::string &connect_address, const ParsedHttpUrl &original)
{
    const std::string authority = trim_ascii(connect_address);
    if (authority.empty() ||
        authority.find('/') != std::string::npos ||
        authority.find('?') != std::string::npos ||
        authority.find('#') != std::string::npos ||
        authority.find('@') != std::string::npos) {
        return {};
    }

    std::string host;
    std::string port;
    bool has_connect_port = false;
    bool bracketed_ipv6 = false;

    if (authority.front() == '[') {
        const size_t host_end = authority.find(']');
        if (host_end == std::string::npos || host_end == 1) {
            return {};
        }

        bracketed_ipv6 = true;
        host = authority.substr(1, host_end - 1);
        if (host_end + 1 < authority.size()) {
            if (authority[host_end + 1] != ':' || host_end + 2 >= authority.size()) {
                return {};
            }
            port = authority.substr(host_end + 2);
            has_connect_port = true;
        }
    } else {
        const size_t first_colon = authority.find(':');
        const size_t last_colon = authority.rfind(':');
        if (first_colon == std::string::npos) {
            host = authority;
        } else if (first_colon == last_colon) {
            if (first_colon == 0 || first_colon + 1 >= authority.size()) {
                return {};
            }
            host = authority.substr(0, first_colon);
            port = authority.substr(first_colon + 1);
            has_connect_port = true;
        } else {
            host = authority;
            bracketed_ipv6 = true;
        }
    }

    if (host.empty()) {
        return {};
    }
    if (has_connect_port && !valid_port_string(port)) {
        return {};
    }
    if (!has_connect_port && original.has_port) {
        port = original.port;
    }

    std::string output = bracketed_ipv6 ? bracket_ipv6_host_if_needed(host) : host;
    if (!port.empty()) {
        output += ":" + port;
    }
    return output;
}

struct HaRequestTarget {
    std::string url;
    std::string host_header;
    std::string tls_common_name;
    std::string connect_host;
    int connect_port = 0;
    esp_http_client_addr_type_t addr_type = HTTP_ADDR_TYPE_UNSPEC;
    std::string error;
    bool uses_connect_address = false;
    bool valid = true;
};

HaRequestTarget ha_request_target(const zigbee_mirror::BridgeConfig &config, const char *path)
{
    HaRequestTarget target;
    target.url = ha_api_url(config.home_assistant.url, path);

    if (!is_http_or_https_url(target.url)) {
        target.valid = false;
        target.error = "Home Assistant URL must start with http:// or https://";
        return target;
    }

    const ParsedHttpUrl parsed = parse_http_url(target.url);
    if (!parsed.valid) {
        target.valid = false;
        target.error = "Home Assistant URL is invalid";
        return target;
    }
    if (parsed.has_port && !valid_port_string(parsed.port)) {
        target.valid = false;
        target.error = "Home Assistant URL port is invalid";
        return target;
    }

    target.connect_host = parsed.host;
    target.connect_port = effective_port_for_url(parsed);
    target.addr_type = http_addr_type_for_host(target.connect_host);

    const std::string connect_address = trim_ascii(config.home_assistant.connect_address);
    if (connect_address.empty()) {
        return target;
    }

    const std::string connect_authority = connect_authority_for(connect_address, parsed);
    if (connect_authority.empty()) {
        target.valid = false;
        target.error = "Home Assistant connect address is invalid";
        return target;
    }

    target.url = parsed.scheme + "://" + connect_authority + parsed.rest;
    target.host_header = parsed.authority;
    target.tls_common_name = parsed.host;
    target.uses_connect_address = true;

    const ParsedHttpUrl request = parse_http_url(target.url);
    if (!request.valid) {
        target.valid = false;
        target.error = "Home Assistant connect target URL is invalid";
        return target;
    }
    target.connect_host = request.host;
    target.connect_port = effective_port_for_url(request);
    target.addr_type = http_addr_type_for_host(target.connect_host);
    return target;
}

bool valid_network_mode(const std::string &mode)
{
    return mode == kNetworkModeDhcp || mode == kNetworkModeStatic;
}

void set_error(std::string *error, const std::string &message)
{
    if (error != nullptr) {
        *error = message;
    }
}

bool valid_network_hostname(const std::string &hostname)
{
    if (hostname.empty()) {
        return true;
    }
    if (hostname.size() > 32 || hostname.front() == '-' || hostname.back() == '-') {
        return false;
    }
    for (char ch : hostname) {
        const bool ok = (ch >= 'a' && ch <= 'z') ||
                        (ch >= 'A' && ch <= 'Z') ||
                        (ch >= '0' && ch <= '9') ||
                        ch == '-';
        if (!ok) {
            return false;
        }
    }
    return true;
}

bool parse_ipv4_string(const std::string &value, esp_ip4_addr_t *out)
{
    if (value.empty() || out == nullptr) {
        return false;
    }
    return esp_netif_str_to_ip4(value.c_str(), out) == ESP_OK && out->addr != 0;
}

bool validate_required_ipv4(const std::string &value, const char *field_name, std::string *error)
{
    esp_ip4_addr_t address = {};
    if (!parse_ipv4_string(value, &address)) {
        set_error(error, std::string(field_name) + " must be a valid IPv4 address");
        return false;
    }
    return true;
}

bool validate_optional_ipv4(const std::string &value, const char *field_name, std::string *error)
{
    if (value.empty()) {
        return true;
    }
    esp_ip4_addr_t address = {};
    if (!parse_ipv4_string(value, &address)) {
        set_error(error, std::string(field_name) + " must be a valid IPv4 address");
        return false;
    }
    return true;
}

bool validate_network_config(NetworkConfig *config, std::string *error)
{
    if (config == nullptr) {
        set_error(error, "network config output is null");
        return false;
    }

    config->mode = trim_ascii(config->mode);
    config->hostname = trim_ascii(config->hostname);
    config->ipv4_address = trim_ascii(config->ipv4_address);
    config->ipv4_netmask = trim_ascii(config->ipv4_netmask);
    config->ipv4_gateway = trim_ascii(config->ipv4_gateway);
    config->dns_main = trim_ascii(config->dns_main);
    config->dns_backup = trim_ascii(config->dns_backup);
    config->dns_fallback = trim_ascii(config->dns_fallback);

    if (config->mode.empty()) {
        config->mode = kNetworkModeDhcp;
    }
    if (!valid_network_mode(config->mode)) {
        set_error(error, "network mode must be dhcp or static");
        return false;
    }
    if (!valid_network_hostname(config->hostname)) {
        set_error(error, "hostname must be 32 characters or less and contain only letters, digits, or hyphen");
        return false;
    }
    if (config->mode == kNetworkModeStatic) {
        if (!validate_required_ipv4(config->ipv4_address, "ipv4.address", error) ||
            !validate_required_ipv4(config->ipv4_netmask, "ipv4.netmask", error) ||
            !validate_required_ipv4(config->ipv4_gateway, "ipv4.gateway", error)) {
            return false;
        }
    }
    return validate_optional_ipv4(config->dns_main, "dns.main", error) &&
           validate_optional_ipv4(config->dns_backup, "dns.backup", error) &&
           validate_optional_ipv4(config->dns_fallback, "dns.fallback", error);
}

NetworkConfig read_network_config()
{
    NetworkConfig config;
    config.mode = read_nvs_string(kNetworkConfigNvsNamespace, kNetworkConfigModeKey, kNetworkModeDhcp);
    config.hostname = read_nvs_string(kNetworkConfigNvsNamespace, kNetworkConfigHostnameKey);
    config.ipv4_address = read_nvs_string(kNetworkConfigNvsNamespace, kNetworkConfigIpv4AddressKey);
    config.ipv4_netmask = read_nvs_string(kNetworkConfigNvsNamespace, kNetworkConfigIpv4NetmaskKey);
    config.ipv4_gateway = read_nvs_string(kNetworkConfigNvsNamespace, kNetworkConfigIpv4GatewayKey);
    config.dns_main = read_nvs_string(kNetworkConfigNvsNamespace, kNetworkConfigDnsMainKey);
    config.dns_backup = read_nvs_string(kNetworkConfigNvsNamespace, kNetworkConfigDnsBackupKey);
    config.dns_fallback = read_nvs_string(kNetworkConfigNvsNamespace, kNetworkConfigDnsFallbackKey);

    std::string error;
    if (!validate_network_config(&config, &error)) {
        ESP_LOGW(kTag, "stored network config is invalid and was ignored: %s", error.c_str());
        return {};
    }
    return config;
}

esp_err_t nvs_set_optional_str(nvs_handle_t handle, const char *key, const std::string &value)
{
    if (!value.empty()) {
        return nvs_set_str(handle, key, value.c_str());
    }

    esp_err_t err = nvs_erase_key(handle, key);
    return err == ESP_ERR_NVS_NOT_FOUND ? ESP_OK : err;
}

esp_err_t save_network_config(const NetworkConfig &input)
{
    NetworkConfig config = input;
    std::string error;
    if (!validate_network_config(&config, &error)) {
        ESP_LOGW(kTag, "refusing to save invalid network config: %s", error.c_str());
        return ESP_ERR_INVALID_ARG;
    }

    nvs_handle_t handle = 0;
    esp_err_t err = nvs_open(kNetworkConfigNvsNamespace, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "failed to open network config NVS namespace: %s", esp_err_to_name(err));
        return err;
    }

    err = nvs_set_str(handle, kNetworkConfigModeKey, config.mode.c_str());
    if (err == ESP_OK) {
        err = nvs_set_optional_str(handle, kNetworkConfigHostnameKey, config.hostname);
    }
    if (err == ESP_OK) {
        err = nvs_set_optional_str(handle, kNetworkConfigIpv4AddressKey, config.ipv4_address);
    }
    if (err == ESP_OK) {
        err = nvs_set_optional_str(handle, kNetworkConfigIpv4NetmaskKey, config.ipv4_netmask);
    }
    if (err == ESP_OK) {
        err = nvs_set_optional_str(handle, kNetworkConfigIpv4GatewayKey, config.ipv4_gateway);
    }
    if (err == ESP_OK) {
        err = nvs_set_optional_str(handle, kNetworkConfigDnsMainKey, config.dns_main);
    }
    if (err == ESP_OK) {
        err = nvs_set_optional_str(handle, kNetworkConfigDnsBackupKey, config.dns_backup);
    }
    if (err == ESP_OK) {
        err = nvs_set_optional_str(handle, kNetworkConfigDnsFallbackKey, config.dns_fallback);
    }
    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }
    nvs_close(handle);

    if (err != ESP_OK) {
        ESP_LOGE(kTag, "failed to save network config: %s", esp_err_to_name(err));
    }
    return err;
}

std::string network_config_to_json(const NetworkConfig &config)
{
    return std::string("{\"mode\":\"") + zigbee_mirror::json_escape(config.mode) +
           "\",\"hostname\":\"" + zigbee_mirror::json_escape(config.hostname) +
           "\",\"ipv4\":{\"address\":\"" + zigbee_mirror::json_escape(config.ipv4_address) +
           "\",\"netmask\":\"" + zigbee_mirror::json_escape(config.ipv4_netmask) +
           "\",\"gateway\":\"" + zigbee_mirror::json_escape(config.ipv4_gateway) +
           "\"},\"dns\":{\"main\":\"" + zigbee_mirror::json_escape(config.dns_main) +
           "\",\"backup\":\"" + zigbee_mirror::json_escape(config.dns_backup) +
           "\",\"fallback\":\"" + zigbee_mirror::json_escape(config.dns_fallback) + "\"}}";
}

bool network_configs_equal(const NetworkConfig &a, const NetworkConfig &b)
{
    return a.mode == b.mode &&
           a.hostname == b.hostname &&
           a.ipv4_address == b.ipv4_address &&
           a.ipv4_netmask == b.ipv4_netmask &&
           a.ipv4_gateway == b.ipv4_gateway &&
           a.dns_main == b.dns_main &&
           a.dns_backup == b.dns_backup &&
           a.dns_fallback == b.dns_fallback;
}

std::string network_config_response_json(const NetworkConfig &config)
{
    const bool restart_required = g_eth.network_config_applied &&
                                  !network_configs_equal(config, g_eth.applied_network_config);
    return std::string("{\"ok\":true,\"config\":") + network_config_to_json(config) +
           ",\"restartRequired\":" + (restart_required ? "true" : "false") + "}";
}

bool cjson_string_field(const cJSON *object, const char *key, std::string *value, bool *present)
{
    if (present != nullptr) {
        *present = false;
    }
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, key);
    if (item == nullptr) {
        return true;
    }
    if (present != nullptr) {
        *present = true;
    }
    if (cJSON_IsNull(item)) {
        value->clear();
        return true;
    }
    if (!cJSON_IsString(item) || item->valuestring == nullptr) {
        return false;
    }
    *value = item->valuestring;
    return true;
}

std::string bytes_to_hex_exact(const uint8_t *data, size_t size)
{
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    out.resize(size * 2);
    for (size_t i = 0; i < size; ++i) {
        out[i * 2] = kHex[(data[i] >> 4) & 0x0f];
        out[i * 2 + 1] = kHex[data[i] & 0x0f];
    }
    return out;
}

int hex_value(char ch)
{
    if (ch >= '0' && ch <= '9') {
        return ch - '0';
    }
    if (ch >= 'a' && ch <= 'f') {
        return ch - 'a' + 10;
    }
    if (ch >= 'A' && ch <= 'F') {
        return ch - 'A' + 10;
    }
    return -1;
}

bool hex_to_bytes(const std::string &hex, std::vector<uint8_t> *bytes)
{
    if (bytes == nullptr || hex.size() % 2 != 0) {
        return false;
    }

    std::vector<uint8_t> out;
    out.resize(hex.size() / 2);
    for (size_t i = 0; i < out.size(); ++i) {
        const int high = hex_value(hex[i * 2]);
        const int low = hex_value(hex[i * 2 + 1]);
        if (high < 0 || low < 0) {
            return false;
        }
        out[i] = static_cast<uint8_t>((high << 4) | low);
    }

    *bytes = std::move(out);
    return true;
}

std::string random_hex(size_t byte_count)
{
    std::vector<uint8_t> bytes(byte_count);
    esp_fill_random(bytes.data(), bytes.size());
    return bytes_to_hex_exact(bytes.data(), bytes.size());
}

bool constant_time_equals(const uint8_t *a, const uint8_t *b, size_t size)
{
    uint8_t diff = 0;
    for (size_t i = 0; i < size; ++i) {
        diff |= static_cast<uint8_t>(a[i] ^ b[i]);
    }
    return diff == 0;
}

bool derive_password_hash(const std::string &password,
                          const std::vector<uint8_t> &salt,
                          uint32_t iterations,
                          std::array<uint8_t, kAuthHashBytes> *hash)
{
    if (hash == nullptr || password.empty() || salt.empty() || iterations == 0) {
        return false;
    }

    const int result = mbedtls_pkcs5_pbkdf2_hmac_ext(MBEDTLS_MD_SHA256,
                                                     reinterpret_cast<const unsigned char *>(password.data()),
                                                     password.size(),
                                                     salt.data(),
                                                     salt.size(),
                                                     iterations,
                                                     hash->size(),
                                                     hash->data());
    if (result != 0) {
        ESP_LOGW(kTag, "PBKDF2 failed: %d", result);
        return false;
    }
    return true;
}

uint32_t read_nvs_u32(const char *ns, const char *key, uint32_t fallback = 0, bool *found = nullptr)
{
    if (found != nullptr) {
        *found = false;
    }

    nvs_handle_t handle = 0;
    esp_err_t err = nvs_open(ns, NVS_READONLY, &handle);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        return fallback;
    }
    if (err != ESP_OK) {
        ESP_LOGW(kTag, "failed to open NVS namespace %s: %s", ns, esp_err_to_name(err));
        return fallback;
    }

    uint32_t value = fallback;
    err = nvs_get_u32(handle, key, &value);
    nvs_close(handle);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        return fallback;
    }
    if (err != ESP_OK) {
        ESP_LOGW(kTag, "failed to read NVS key %s/%s: %s", ns, key, esp_err_to_name(err));
        return fallback;
    }

    if (found != nullptr) {
        *found = true;
    }
    return value;
}

bool validate_mqtt_config(MqttConfig *config, std::string *error)
{
    if (config == nullptr) {
        set_error(error, "MQTT config output is null");
        return false;
    }

    config->host = trim_ascii(config->host);
    config->username = trim_ascii(config->username);
    config->discovery_prefix = trim_ascii(config->discovery_prefix);
    config->base_topic = trim_ascii(config->base_topic);
    if (config->discovery_prefix.empty()) {
        config->discovery_prefix = "homeassistant";
    }
    if (config->heartbeat_seconds == 0) {
        config->heartbeat_seconds = kMqttDefaultHeartbeatSeconds;
    }

    if (config->host.size() > kMqttMaxHostnameLength ||
        config->host.find("://") != std::string::npos ||
        std::any_of(config->host.begin(), config->host.end(), [](unsigned char ch) { return std::isspace(ch); })) {
        set_error(error, "MQTT host must be a hostname or IP address without a URI scheme");
        return false;
    }
    if (config->enabled && config->host.empty()) {
        set_error(error, "MQTT host is required when MQTT is enabled");
        return false;
    }
    if (config->port == 0) {
        set_error(error, "MQTT port must be between 1 and 65535");
        return false;
    }
    if (config->username.size() > kMqttMaxUsernameLength) {
        set_error(error, "MQTT username is too long");
        return false;
    }
    if (config->password.size() > kMqttMaxPasswordLength) {
        set_error(error, "MQTT password is too long");
        return false;
    }
    if (config->ca_cert_pem.size() > kMqttMaxCaCertLength) {
        set_error(error, "MQTT CA certificate is too large");
        return false;
    }
    if (config->heartbeat_seconds < kMqttMinHeartbeatSeconds ||
        config->heartbeat_seconds > kMqttMaxHeartbeatSeconds) {
        set_error(error, "MQTT heartbeat must be between 10 and 3600 seconds");
        return false;
    }
    if (!zigbee_mirror::validate_mqtt_topic_prefix(config->discovery_prefix,
                                                    kMqttMaxTopicLength,
                                                    error)) {
        return false;
    }
    if (!config->base_topic.empty() &&
        !zigbee_mirror::validate_mqtt_topic_prefix(config->base_topic,
                                                    kMqttMaxTopicLength,
                                                    error)) {
        return false;
    }

    config->password_configured = !config->password.empty();
    config->ca_cert_configured = !config->ca_cert_pem.empty();
    return true;
}

MqttConfig read_mqtt_config()
{
    MqttConfig config;
    config.enabled = read_nvs_bool(kMqttConfigNvsNamespace, kMqttEnabledNvsKey, false);
    config.host = read_nvs_string(kMqttConfigNvsNamespace, kMqttHostNvsKey);
    config.port = static_cast<uint16_t>(std::min<uint32_t>(65535,
        read_nvs_u32(kMqttConfigNvsNamespace, kMqttPortNvsKey, 1883)));
    config.tls = read_nvs_bool(kMqttConfigNvsNamespace, kMqttTlsNvsKey, false);
    config.username = read_nvs_string(kMqttConfigNvsNamespace, kMqttUsernameNvsKey);
    config.password = read_nvs_string(kMqttConfigNvsNamespace, kMqttPasswordNvsKey);
    config.password_configured = !config.password.empty();
    config.ca_cert_pem = read_nvs_string(kMqttConfigNvsNamespace, kMqttCaCertNvsKey);
    config.ca_cert_configured = !config.ca_cert_pem.empty();
    config.skip_cert_common_name_check = read_nvs_bool(kMqttConfigNvsNamespace,
                                                        kMqttSkipCnNvsKey,
                                                        false);
    config.discovery_prefix = read_nvs_string(kMqttConfigNvsNamespace,
                                               kMqttDiscoveryPrefixNvsKey,
                                               "homeassistant");
    config.base_topic = read_nvs_string(kMqttConfigNvsNamespace, kMqttBaseTopicNvsKey);
    config.heartbeat_seconds = read_nvs_u32(kMqttConfigNvsNamespace,
                                             kMqttHeartbeatNvsKey,
                                             kMqttDefaultHeartbeatSeconds);

    std::string error;
    if (!validate_mqtt_config(&config, &error)) {
        ESP_LOGW(kTag, "stored MQTT config is invalid; MQTT disabled: %s", error.c_str());
        config.enabled = false;
        config.port = config.tls ? 8883 : 1883;
        config.discovery_prefix = "homeassistant";
        config.base_topic.clear();
        config.heartbeat_seconds = kMqttDefaultHeartbeatSeconds;
    }
    return config;
}

esp_err_t save_mqtt_config(const MqttConfig &input)
{
    MqttConfig config = input;
    std::string error;
    if (!validate_mqtt_config(&config, &error)) {
        ESP_LOGW(kTag, "refusing to save invalid MQTT config: %s", error.c_str());
        return ESP_ERR_INVALID_ARG;
    }

    nvs_handle_t handle = 0;
    esp_err_t err = nvs_open(kMqttConfigNvsNamespace, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        return err;
    }
    err = nvs_set_u8(handle, kMqttEnabledNvsKey, config.enabled ? 1 : 0);
    if (err == ESP_OK) err = nvs_set_optional_str(handle, kMqttHostNvsKey, config.host);
    if (err == ESP_OK) err = nvs_set_u32(handle, kMqttPortNvsKey, config.port);
    if (err == ESP_OK) err = nvs_set_u8(handle, kMqttTlsNvsKey, config.tls ? 1 : 0);
    if (err == ESP_OK) err = nvs_set_optional_str(handle, kMqttUsernameNvsKey, config.username);
    if (err == ESP_OK) err = nvs_set_optional_str(handle, kMqttPasswordNvsKey, config.password);
    if (err == ESP_OK) err = nvs_set_optional_str(handle, kMqttCaCertNvsKey, config.ca_cert_pem);
    if (err == ESP_OK) {
        err = nvs_set_u8(handle,
                         kMqttSkipCnNvsKey,
                         config.skip_cert_common_name_check ? 1 : 0);
    }
    if (err == ESP_OK) {
        err = nvs_set_str(handle, kMqttDiscoveryPrefixNvsKey, config.discovery_prefix.c_str());
    }
    if (err == ESP_OK) err = nvs_set_optional_str(handle, kMqttBaseTopicNvsKey, config.base_topic);
    if (err == ESP_OK) err = nvs_set_u32(handle, kMqttHeartbeatNvsKey, config.heartbeat_seconds);
    if (err == ESP_OK) err = nvs_commit(handle);
    nvs_close(handle);
    return err;
}

std::string mqtt_config_to_json(const MqttConfig &config, bool include_secrets)
{
    std::string body = "{\"enabled\":" + std::string(config.enabled ? "true" : "false") +
                       ",\"host\":\"" + zigbee_mirror::json_escape(config.host) +
                       "\",\"port\":" + std::to_string(config.port) +
                       ",\"tls\":" + (config.tls ? "true" : "false") +
                       ",\"username\":\"" + zigbee_mirror::json_escape(config.username) + "\"";
    if (include_secrets) {
        body += ",\"password\":\"" + zigbee_mirror::json_escape(config.password) + "\"";
        body += ",\"caCertPem\":\"" + zigbee_mirror::json_escape(config.ca_cert_pem) + "\"";
    } else {
        body += ",\"passwordConfigured\":" + std::string(config.password_configured ? "true" : "false");
        body += ",\"caCertConfigured\":" + std::string(config.ca_cert_configured ? "true" : "false");
    }
    body += ",\"skipHostnameCheck\":" +
            std::string(config.skip_cert_common_name_check ? "true" : "false") +
            ",\"discoveryPrefix\":\"" + zigbee_mirror::json_escape(config.discovery_prefix) +
            "\",\"baseTopic\":\"" + zigbee_mirror::json_escape(config.base_topic) +
            "\",\"heartbeatSeconds\":" + std::to_string(config.heartbeat_seconds) + "}";
    return body;
}

bool apply_mqtt_config_json(const std::string &json, MqttConfig *config, std::string *error)
{
    if (config == nullptr) {
        set_error(error, "MQTT config output is null");
        return false;
    }
    cJSON *root = cJSON_ParseWithLength(json.c_str(), json.size());
    if (root == nullptr || !cJSON_IsObject(root)) {
        cJSON_Delete(root);
        set_error(error, "MQTT config JSON must be an object");
        return false;
    }
    const cJSON *object = cJSON_GetObjectItemCaseSensitive(root, "config");
    if (object == nullptr) object = root;
    if (!cJSON_IsObject(object)) {
        cJSON_Delete(root);
        set_error(error, "MQTT config must be an object");
        return false;
    }

    auto read_bool = [&](const char *key, bool *value) -> bool {
        const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, key);
        if (item == nullptr) return true;
        if (!cJSON_IsBool(item)) return false;
        *value = cJSON_IsTrue(item);
        return true;
    };
    auto read_u32 = [&](const char *key, uint32_t *value) -> bool {
        const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, key);
        if (item == nullptr) return true;
        if (!cJSON_IsNumber(item) || item->valuedouble < 0 ||
            item->valuedouble > 4294967295.0 || item->valuedouble != item->valueint) {
            return false;
        }
        *value = static_cast<uint32_t>(item->valuedouble);
        return true;
    };

    if (!read_bool("enabled", &config->enabled) ||
        !read_bool("tls", &config->tls) ||
        !read_bool("skipHostnameCheck", &config->skip_cert_common_name_check)) {
        cJSON_Delete(root);
        set_error(error, "MQTT enabled, tls and skipHostnameCheck must be booleans");
        return false;
    }

    bool present = false;
    std::string value;
    const char *string_fields[] = {"host", "username", "password", "caCertPem", "discoveryPrefix", "baseTopic"};
    for (const char *field : string_fields) {
        if (!cjson_string_field(object, field, &value, &present)) {
            cJSON_Delete(root);
            set_error(error, std::string("MQTT ") + field + " must be a string or null");
            return false;
        }
        if (!present) continue;
        if (std::strcmp(field, "host") == 0) config->host = value;
        else if (std::strcmp(field, "username") == 0) config->username = value;
        else if (std::strcmp(field, "password") == 0) config->password = value;
        else if (std::strcmp(field, "caCertPem") == 0) config->ca_cert_pem = value;
        else if (std::strcmp(field, "discoveryPrefix") == 0) config->discovery_prefix = value;
        else if (std::strcmp(field, "baseTopic") == 0) config->base_topic = value;
    }

    uint32_t port = config->port;
    uint32_t heartbeat = config->heartbeat_seconds;
    if (!read_u32("port", &port) || port == 0 || port > 65535 ||
        !read_u32("heartbeatSeconds", &heartbeat)) {
        cJSON_Delete(root);
        set_error(error, "MQTT port or heartbeatSeconds is invalid");
        return false;
    }
    config->port = static_cast<uint16_t>(port);
    config->heartbeat_seconds = heartbeat;
    cJSON_Delete(root);
    return validate_mqtt_config(config, error);
}

AuthConfig read_auth_config()
{
    AuthConfig config;
    bool salt_found = false;
    bool hash_found = false;
    bool iterations_found = false;
    config.salt_hex = read_nvs_string(kAuthNvsNamespace, kAuthSaltKey, {}, &salt_found);
    config.hash_hex = read_nvs_string(kAuthNvsNamespace, kAuthHashKey, {}, &hash_found);
    config.iterations = read_nvs_u32(kAuthNvsNamespace,
                                     kAuthIterationsKey,
                                     kAuthPbkdf2Iterations,
                                     &iterations_found);
    if (!iterations_found || config.iterations == 0) {
        config.iterations = kAuthPbkdf2Iterations;
    }
    config.configured = salt_found &&
                        hash_found &&
                        config.salt_hex.size() == kAuthSaltBytes * 2 &&
                        config.hash_hex.size() == kAuthHashBytes * 2;
    return config;
}

bool auth_password_policy_ok(const std::string &password, std::string *error)
{
    if (password.size() < kAuthPasswordMinLength) {
        set_error(error, "password must be at least 8 characters");
        return false;
    }
    if (password.size() > kAuthPasswordMaxLength) {
        set_error(error, "password must be 128 characters or less");
        return false;
    }
    return true;
}

esp_err_t save_admin_password(const std::string &password)
{
    std::string policy_error;
    if (!auth_password_policy_ok(password, &policy_error)) {
        ESP_LOGW(kTag, "refusing to save admin password: %s", policy_error.c_str());
        return ESP_ERR_INVALID_ARG;
    }

    std::vector<uint8_t> salt(kAuthSaltBytes);
    esp_fill_random(salt.data(), salt.size());
    std::array<uint8_t, kAuthHashBytes> hash = {};
    if (!derive_password_hash(password, salt, kAuthPbkdf2Iterations, &hash)) {
        return ESP_FAIL;
    }

    nvs_handle_t handle = 0;
    esp_err_t err = nvs_open(kAuthNvsNamespace, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "failed to open auth NVS namespace: %s", esp_err_to_name(err));
        return err;
    }

    const std::string salt_hex = bytes_to_hex_exact(salt.data(), salt.size());
    const std::string hash_hex = bytes_to_hex_exact(hash.data(), hash.size());
    err = nvs_set_str(handle, kAuthSaltKey, salt_hex.c_str());
    if (err == ESP_OK) {
        err = nvs_set_str(handle, kAuthHashKey, hash_hex.c_str());
    }
    if (err == ESP_OK) {
        err = nvs_set_u32(handle, kAuthIterationsKey, kAuthPbkdf2Iterations);
    }
    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }
    nvs_close(handle);

    if (err != ESP_OK) {
        ESP_LOGE(kTag, "failed to save auth config: %s", esp_err_to_name(err));
    }
    return err;
}

bool verify_admin_password(const std::string &password)
{
    const AuthConfig config = read_auth_config();
    if (!config.configured) {
        return false;
    }

    std::vector<uint8_t> salt;
    std::vector<uint8_t> expected_hash;
    if (!hex_to_bytes(config.salt_hex, &salt) ||
        !hex_to_bytes(config.hash_hex, &expected_hash) ||
        expected_hash.size() != kAuthHashBytes) {
        return false;
    }

    std::array<uint8_t, kAuthHashBytes> actual_hash = {};
    if (!derive_password_hash(password, salt, config.iterations, &actual_hash)) {
        return false;
    }

    return constant_time_equals(actual_hash.data(), expected_hash.data(), expected_hash.size());
}

std::string request_header_string(httpd_req_t *req, const char *key, size_t max_size = 1024)
{
    const size_t value_len = httpd_req_get_hdr_value_len(req, key);
    if (value_len == 0 || value_len > max_size) {
        return {};
    }

    std::vector<char> value(value_len + 1);
    if (httpd_req_get_hdr_value_str(req, key, value.data(), value.size()) != ESP_OK) {
        return {};
    }
    return std::string(value.data());
}

std::string cookie_value(const std::string &cookie_header, const std::string &name)
{
    size_t pos = 0;
    while (pos < cookie_header.size()) {
        while (pos < cookie_header.size() && (cookie_header[pos] == ' ' || cookie_header[pos] == ';')) {
            ++pos;
        }

        const size_t end = cookie_header.find(';', pos);
        const std::string part = cookie_header.substr(pos, end == std::string::npos ? std::string::npos : end - pos);
        const size_t eq = part.find('=');
        if (eq != std::string::npos && part.substr(0, eq) == name) {
            return part.substr(eq + 1);
        }

        if (end == std::string::npos) {
            break;
        }
        pos = end + 1;
    }
    return {};
}

std::string session_token_from_request(httpd_req_t *req)
{
    return cookie_value(request_header_string(req, "Cookie", 2048), kAuthSessionCookieName);
}

std::string auth_token_preview(const std::string &token)
{
    if (token.empty()) {
        return "none";
    }
    if (token.size() <= 8) {
        return token;
    }
    return token.substr(0, 8) + "...";
}

std::string session_cookie_header_value(const std::string &token)
{
    return std::string(kAuthSessionCookieName) + "=" + token +
           "; Max-Age=86400; Path=/; HttpOnly; SameSite=Strict";
}

const char *clear_session_cookie_header_value()
{
    return "zm_session=; Max-Age=0; Path=/; HttpOnly; SameSite=Strict";
}

void auth_sessions_cleanup_locked(int64_t now_us)
{
    for (AuthSession &session : g_auth_sessions) {
        if (session.active && session.expires_at_us <= now_us) {
            session = {};
        }
    }
}

size_t active_auth_session_count()
{
    size_t count = 0;
    const int64_t now_us = esp_timer_get_time();
    if (g_auth_lock != nullptr) {
        xSemaphoreTake(g_auth_lock, portMAX_DELAY);
    }
    auth_sessions_cleanup_locked(now_us);
    for (const AuthSession &session : g_auth_sessions) {
        if (session.active) {
            ++count;
        }
    }
    if (g_auth_lock != nullptr) {
        xSemaphoreGive(g_auth_lock);
    }
    return count;
}

AuthSessionView create_auth_session()
{
    AuthSessionView view;
    view.authenticated = true;
    view.token = random_hex(kAuthSessionTokenBytes);
    view.csrf_token = random_hex(kAuthCsrfTokenBytes);
    view.expires_at_us = esp_timer_get_time() + kAuthSessionMaxAgeUs;
    const std::string cookie_header = session_cookie_header_value(view.token);

    if (g_auth_lock != nullptr) {
        xSemaphoreTake(g_auth_lock, portMAX_DELAY);
    }
    auth_sessions_cleanup_locked(esp_timer_get_time());
    AuthSession *slot = nullptr;
    for (AuthSession &session : g_auth_sessions) {
        if (!session.active) {
            slot = &session;
            break;
        }
    }
    if (slot == nullptr) {
        slot = &g_auth_sessions[0];
        for (AuthSession &session : g_auth_sessions) {
            if (session.expires_at_us < slot->expires_at_us) {
                slot = &session;
            }
        }
    }
    slot->active = true;
    slot->token = view.token;
    slot->csrf_token = view.csrf_token;
    slot->cookie_header = cookie_header;
    slot->expires_at_us = view.expires_at_us;
    if (g_auth_lock != nullptr) {
        xSemaphoreGive(g_auth_lock);
    }

    return view;
}

AuthSessionView auth_session_from_token(const std::string &token)
{
    AuthSessionView view;
    if (token.empty()) {
        return view;
    }

    const int64_t now_us = esp_timer_get_time();
    if (g_auth_lock != nullptr) {
        xSemaphoreTake(g_auth_lock, portMAX_DELAY);
    }
    auth_sessions_cleanup_locked(now_us);
    for (AuthSession &session : g_auth_sessions) {
        if (session.active && session.token == token) {
            session.expires_at_us = now_us + kAuthSessionMaxAgeUs;
            view.authenticated = true;
            view.token = session.token;
            view.csrf_token = session.csrf_token;
            view.expires_at_us = session.expires_at_us;
            break;
        }
    }
    if (g_auth_lock != nullptr) {
        xSemaphoreGive(g_auth_lock);
    }

    return view;
}

AuthSessionView auth_session_from_request(httpd_req_t *req)
{
    return auth_session_from_token(session_token_from_request(req));
}

esp_err_t set_session_cookie_header(httpd_req_t *req, const AuthSessionView &session)
{
    if (req == nullptr || session.token.empty()) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t err = ESP_ERR_NOT_FOUND;
    if (g_auth_lock != nullptr) {
        xSemaphoreTake(g_auth_lock, portMAX_DELAY);
    }
    for (AuthSession &stored : g_auth_sessions) {
        if (stored.active && stored.token == session.token) {
            if (stored.cookie_header.empty()) {
                stored.cookie_header = session_cookie_header_value(stored.token);
            }
            err = httpd_resp_set_hdr(req, "Set-Cookie", stored.cookie_header.c_str());
            break;
        }
    }
    if (g_auth_lock != nullptr) {
        xSemaphoreGive(g_auth_lock);
    }

    if (err != ESP_OK) {
        ESP_LOGW(kTag, "failed to attach auth session cookie: session=%s err=%s",
                 auth_token_preview(session.token).c_str(),
                 esp_err_to_name(err));
    }
    return err;
}

void destroy_auth_session(httpd_req_t *req)
{
    const std::string token = session_token_from_request(req);
    if (token.empty()) {
        return;
    }

    if (g_auth_lock != nullptr) {
        xSemaphoreTake(g_auth_lock, portMAX_DELAY);
    }
    for (AuthSession &session : g_auth_sessions) {
        if (session.active && session.token == token) {
            session = {};
            break;
        }
    }
    if (g_auth_lock != nullptr) {
        xSemaphoreGive(g_auth_lock);
    }
}

bool auth_login_locked(uint32_t *remaining_seconds)
{
    const int64_t now_us = esp_timer_get_time();
    bool locked = false;
    int64_t until_us = 0;
    if (g_auth_lock != nullptr) {
        xSemaphoreTake(g_auth_lock, portMAX_DELAY);
    }
    if (g_auth_login_locked_until_us > now_us) {
        locked = true;
        until_us = g_auth_login_locked_until_us;
    }
    if (g_auth_lock != nullptr) {
        xSemaphoreGive(g_auth_lock);
    }

    if (remaining_seconds != nullptr) {
        *remaining_seconds = locked ? static_cast<uint32_t>((until_us - now_us + 999999LL) / 1000000LL) : 0;
    }
    return locked;
}

void auth_record_login_result(bool success)
{
    if (g_auth_lock != nullptr) {
        xSemaphoreTake(g_auth_lock, portMAX_DELAY);
    }
    if (success) {
        g_auth_failed_login_count = 0;
        g_auth_login_locked_until_us = 0;
    } else {
        ++g_auth_failed_login_count;
        if (g_auth_failed_login_count >= kAuthMaxFailedLogins) {
            g_auth_login_locked_until_us = esp_timer_get_time() + kAuthLoginLockoutUs;
            g_auth_failed_login_count = 0;
        }
    }
    if (g_auth_lock != nullptr) {
        xSemaphoreGive(g_auth_lock);
    }
}

bool parse_password_json(const std::string &body, std::string *password, std::string *error)
{
    cJSON *root = cJSON_ParseWithLength(body.c_str(), body.size());
    if (root == nullptr) {
        set_error(error, "request JSON is invalid");
        return false;
    }
    if (!cJSON_IsObject(root)) {
        cJSON_Delete(root);
        set_error(error, "request must be an object");
        return false;
    }

    bool present = false;
    std::string parsed;
    if (!cjson_string_field(root, "password", &parsed, &present) || !present) {
        cJSON_Delete(root);
        set_error(error, "password is required");
        return false;
    }

    cJSON_Delete(root);
    *password = parsed;
    return true;
}

std::string auth_status_json(const AuthConfig &config, const AuthSessionView &session)
{
    std::string body = "{\"ok\":true,\"configured\":";
    body += config.configured ? "true" : "false";
    body += ",\"authenticated\":";
    body += session.authenticated ? "true" : "false";
    body += ",\"passwordMinLength\":";
    body += std::to_string(kAuthPasswordMinLength);
    body += ",\"csrfToken\":";
    if (session.authenticated) {
        body += "\"";
        body += zigbee_mirror::json_escape(session.csrf_token);
        body += "\"";
    } else {
        body += "null";
    }
    body += "}";
    return body;
}

esp_err_t require_authenticated(httpd_req_t *req)
{
    if (!read_auth_config().configured) {
        httpd_resp_send_err(req, HTTPD_401_UNAUTHORIZED, "admin setup required");
        return ESP_FAIL;
    }

    const std::string token = session_token_from_request(req);
    const AuthSessionView session = auth_session_from_token(token);
    if (!session.authenticated) {
        ESP_LOGW(kTag, "auth required: uri=%s reason=%s token=%s active_sessions=%u",
                 req != nullptr && req->uri != nullptr ? req->uri : "?",
                 token.empty() ? "missing_cookie" : "unknown_session",
                 auth_token_preview(token).c_str(),
                 static_cast<unsigned>(active_auth_session_count()));
        httpd_resp_send_err(req, HTTPD_401_UNAUTHORIZED, "authentication required");
        return ESP_FAIL;
    }

    return ESP_OK;
}

esp_err_t require_csrf(httpd_req_t *req)
{
    const AuthSessionView session = auth_session_from_request(req);
    if (!session.authenticated) {
        httpd_resp_send_err(req, HTTPD_401_UNAUTHORIZED, "authentication required");
        return ESP_FAIL;
    }

    const std::string csrf_header = request_header_string(req, kAuthCsrfHeaderName, 256);
    if (csrf_header.empty() || csrf_header != session.csrf_token) {
        httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, "CSRF token required");
        return ESP_FAIL;
    }

    return ESP_OK;
}

esp_err_t require_api_auth(httpd_req_t *req, bool csrf = false)
{
    if (require_authenticated(req) != ESP_OK) {
        return ESP_FAIL;
    }
    if (csrf && require_csrf(req) != ESP_OK) {
        return ESP_FAIL;
    }
    return ESP_OK;
}

bool apply_network_config_json(const std::string &json, NetworkConfig *config, std::string *error)
{
    if (config == nullptr) {
        set_error(error, "network config output is null");
        return false;
    }

    cJSON *root = cJSON_ParseWithLength(json.c_str(), json.size());
    if (root == nullptr) {
        set_error(error, "network config JSON is invalid");
        return false;
    }
    if (!cJSON_IsObject(root)) {
        cJSON_Delete(root);
        set_error(error, "network config must be an object");
        return false;
    }

    const cJSON *config_object = cJSON_GetObjectItemCaseSensitive(root, "config");
    if (config_object == nullptr) {
        config_object = root;
    }
    if (!cJSON_IsObject(config_object)) {
        cJSON_Delete(root);
        set_error(error, "config must be an object");
        return false;
    }

    bool present = false;
    std::string value;
    if (!cjson_string_field(config_object, "mode", &value, &present)) {
        cJSON_Delete(root);
        set_error(error, "mode must be a string");
        return false;
    }
    if (present) {
        config->mode = value;
    }
    if (!cjson_string_field(config_object, "hostname", &value, &present)) {
        cJSON_Delete(root);
        set_error(error, "hostname must be a string");
        return false;
    }
    if (present) {
        config->hostname = value;
    }

    const cJSON *ipv4 = cJSON_GetObjectItemCaseSensitive(config_object, "ipv4");
    if (ipv4 != nullptr) {
        if (!cJSON_IsObject(ipv4)) {
            cJSON_Delete(root);
            set_error(error, "ipv4 must be an object");
            return false;
        }
        if (!cjson_string_field(ipv4, "address", &value, &present)) {
            cJSON_Delete(root);
            set_error(error, "ipv4.address must be a string");
            return false;
        }
        if (present) {
            config->ipv4_address = value;
        }
        if (!cjson_string_field(ipv4, "netmask", &value, &present)) {
            cJSON_Delete(root);
            set_error(error, "ipv4.netmask must be a string");
            return false;
        }
        if (present) {
            config->ipv4_netmask = value;
        }
        if (!cjson_string_field(ipv4, "gateway", &value, &present)) {
            cJSON_Delete(root);
            set_error(error, "ipv4.gateway must be a string");
            return false;
        }
        if (present) {
            config->ipv4_gateway = value;
        }
    }

    const cJSON *dns = cJSON_GetObjectItemCaseSensitive(config_object, "dns");
    if (dns != nullptr) {
        if (!cJSON_IsObject(dns)) {
            cJSON_Delete(root);
            set_error(error, "dns must be an object");
            return false;
        }
        if (!cjson_string_field(dns, "main", &value, &present)) {
            cJSON_Delete(root);
            set_error(error, "dns.main must be a string");
            return false;
        }
        if (present) {
            config->dns_main = value;
        }
        if (!cjson_string_field(dns, "backup", &value, &present)) {
            cJSON_Delete(root);
            set_error(error, "dns.backup must be a string");
            return false;
        }
        if (present) {
            config->dns_backup = value;
        }
        if (!cjson_string_field(dns, "fallback", &value, &present)) {
            cJSON_Delete(root);
            set_error(error, "dns.fallback must be a string");
            return false;
        }
        if (present) {
            config->dns_fallback = value;
        }
    }

    cJSON_Delete(root);
    return validate_network_config(config, error);
}

esp_err_t set_dns_server_if_configured(esp_netif_t *netif, esp_netif_dns_type_t type, const std::string &address)
{
    if (netif == nullptr || address.empty()) {
        return ESP_OK;
    }

    esp_ip4_addr_t ip4 = {};
    if (!parse_ipv4_string(address, &ip4)) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_netif_dns_info_t dns = {};
    dns.ip.type = ESP_IPADDR_TYPE_V4;
    dns.ip.u_addr.ip4 = ip4;
    return esp_netif_set_dns_info(netif, type, &dns);
}

esp_err_t apply_network_dns_config(esp_netif_t *netif, const NetworkConfig &config)
{
    ESP_RETURN_ON_ERROR(set_dns_server_if_configured(netif, ESP_NETIF_DNS_MAIN, config.dns_main),
                        kTag,
                        "set main DNS failed");
    ESP_RETURN_ON_ERROR(set_dns_server_if_configured(netif, ESP_NETIF_DNS_BACKUP, config.dns_backup),
                        kTag,
                        "set backup DNS failed");
    ESP_RETURN_ON_ERROR(set_dns_server_if_configured(netif, ESP_NETIF_DNS_FALLBACK, config.dns_fallback),
                        kTag,
                        "set fallback DNS failed");
    return ESP_OK;
}

esp_err_t apply_network_config_to_netif(esp_netif_t *netif, const NetworkConfig &input)
{
    if (netif == nullptr) {
        return ESP_ERR_INVALID_ARG;
    }

    NetworkConfig config = input;
    std::string error;
    if (!validate_network_config(&config, &error)) {
        ESP_LOGW(kTag, "network config was not applied: %s", error.c_str());
        return ESP_ERR_INVALID_ARG;
    }

    if (!config.hostname.empty()) {
        ESP_RETURN_ON_ERROR(esp_netif_set_hostname(netif, config.hostname.c_str()), kTag, "set hostname failed");
    }

    if (config.mode == kNetworkModeStatic) {
        esp_err_t err = esp_netif_dhcpc_stop(netif);
        if (err == ESP_ERR_ESP_NETIF_DHCP_ALREADY_STOPPED) {
            err = ESP_OK;
        }
        ESP_RETURN_ON_ERROR(err, kTag, "stop DHCP client failed");

        esp_netif_ip_info_t ip_info = {};
        parse_ipv4_string(config.ipv4_address, &ip_info.ip);
        parse_ipv4_string(config.ipv4_netmask, &ip_info.netmask);
        parse_ipv4_string(config.ipv4_gateway, &ip_info.gw);
        ESP_RETURN_ON_ERROR(esp_netif_set_ip_info(netif, &ip_info), kTag, "set static IPv4 failed");
    }

    ESP_RETURN_ON_ERROR(apply_network_dns_config(netif, config), kTag, "set DNS failed");
    g_eth.applied_network_config = config;
    g_eth.network_config_applied = true;
    return ESP_OK;
}

esp_err_t ha_http_event_handler(esp_http_client_event_t *event)
{
    if (event == nullptr || event->user_data == nullptr) {
        return ESP_OK;
    }

    auto *capture = static_cast<HaHttpCapture *>(event->user_data);
    if (event->event_id != HTTP_EVENT_ON_DATA || event->data == nullptr || event->data_len <= 0) {
        return ESP_OK;
    }

    const size_t next_size = capture->body.size() + static_cast<size_t>(event->data_len);
    if (next_size > capture->max_size) {
        capture->overflow = true;
        return ESP_FAIL;
    }

    capture->body.append(static_cast<const char *>(event->data), static_cast<size_t>(event->data_len));
    return ESP_OK;
}

bool ha_entities_fail(HaEntitiesStreamCapture *capture, const char *message)
{
    if (capture != nullptr) {
        capture->failed = true;
        capture->error = message != nullptr ? message : "Home Assistant states stream failed";
    }
    return false;
}

bool ha_entities_parse_current_object(HaEntitiesStreamCapture *capture)
{
    if (capture == nullptr || capture->entities == nullptr) {
        return ha_entities_fail(capture, "Home Assistant entity stream output is not configured");
    }

    zigbee_mirror::HaEntityInfo entity;
    bool matched = false;
    std::string error;
    if (!zigbee_mirror::parse_ha_state_object_json(capture->object_json,
                                                   capture->filter_domain,
                                                   &entity,
                                                   &matched,
                                                   &error)) {
        capture->failed = true;
        capture->error = error.empty() ? "failed to parse Home Assistant state object" : error;
        return false;
    }

    ++capture->parsed_objects;
    if (matched) {
        capture->entities->push_back(std::move(entity));
        ++capture->matched_objects;
    }
    capture->object_json.clear();
    return true;
}

bool ha_entities_stream_char(HaEntitiesStreamCapture *capture, char ch)
{
    if (capture == nullptr || capture->failed) {
        return false;
    }

    if (!capture->array_started) {
        if (std::isspace(static_cast<unsigned char>(ch))) {
            return true;
        }
        if (ch == '[') {
            capture->array_started = true;
            return true;
        }
        return ha_entities_fail(capture, "Home Assistant states response must be a JSON array");
    }

    if (capture->complete) {
        if (std::isspace(static_cast<unsigned char>(ch))) {
            return true;
        }
        return ha_entities_fail(capture, "unexpected data after Home Assistant states array");
    }

    if (!capture->capturing_object) {
        if (std::isspace(static_cast<unsigned char>(ch)) || ch == ',') {
            return true;
        }
        if (ch == ']') {
            capture->complete = true;
            return true;
        }
        if (ch != '{') {
            return ha_entities_fail(capture, "expected Home Assistant state object");
        }
        capture->capturing_object = true;
        capture->object_depth = 0;
        capture->in_string = false;
        capture->escape = false;
        capture->object_json.clear();
    }

    if (capture->object_json.size() >= kHaStatesMaxObjectBytes) {
        return ha_entities_fail(capture, "Home Assistant state object is too large");
    }
    capture->object_json.push_back(ch);

    if (capture->in_string) {
        if (capture->escape) {
            capture->escape = false;
        } else if (ch == '\\') {
            capture->escape = true;
        } else if (ch == '"') {
            capture->in_string = false;
        }
        return true;
    }

    if (ch == '"') {
        capture->in_string = true;
        return true;
    }
    if (ch == '{') {
        ++capture->object_depth;
        return true;
    }
    if (ch != '}') {
        return true;
    }

    --capture->object_depth;
    if (capture->object_depth < 0) {
        return ha_entities_fail(capture, "unexpected '}' in Home Assistant states response");
    }
    if (capture->object_depth == 0) {
        capture->capturing_object = false;
        return ha_entities_parse_current_object(capture);
    }
    return true;
}

esp_err_t ha_entities_http_event_handler(esp_http_client_event_t *event)
{
    if (event == nullptr || event->user_data == nullptr) {
        return ESP_OK;
    }
    if (event->event_id != HTTP_EVENT_ON_DATA || event->data == nullptr || event->data_len <= 0) {
        return ESP_OK;
    }

    auto *capture = static_cast<HaEntitiesStreamCapture *>(event->user_data);
    const char *data = static_cast<const char *>(event->data);
    for (int i = 0; i < event->data_len; ++i) {
        ++capture->source_bytes;
        if (capture->source_bytes > kHaStatesMaxSourceBytes) {
            ha_entities_fail(capture, "Home Assistant states response is too large");
            return ESP_FAIL;
        }
        if (!ha_entities_stream_char(capture, data[i])) {
            return ESP_FAIL;
        }
    }
    return ESP_OK;
}

HaHttpResult ha_rest_get(const zigbee_mirror::BridgeConfig &config,
                         const char *path,
                         size_t max_response_bytes,
                         uint32_t timeout_ms = kHaHttpTimeoutMs,
                         bool log_request = true)
{
    HaHttpResult result;
    if (!ha_config_ready(config)) {
        result.err = ESP_ERR_INVALID_STATE;
        result.message = "Home Assistant URL or token is not configured";
        return result;
    }

    const HaRequestTarget target = ha_request_target(config, path);
    result.request_url = target.url;
    result.host_header = target.host_header;
    result.tls_common_name = target.tls_common_name;
    result.connect_host = target.connect_host;
    result.connect_port = target.connect_port;
    result.addr_type = http_addr_type_label(target.addr_type);
    result.uses_connect_address = target.uses_connect_address;
    if (!target.valid) {
        result.err = ESP_ERR_INVALID_ARG;
        result.message = target.error;
        return result;
    }

    HaHttpCapture capture;
    capture.max_size = max_response_bytes;

    esp_http_client_config_t http_config = {};
    http_config.url = target.url.c_str();
    http_config.timeout_ms = timeout_ms;
    http_config.event_handler = ha_http_event_handler;
    http_config.user_data = &capture;
    http_config.buffer_size = 2048;
    http_config.buffer_size_tx = 1024;
    http_config.addr_type = target.addr_type;

    if (is_https_url(target.url)) {
        const std::string tls_mode = config.home_assistant.tls_mode.empty() ? "system" : config.home_assistant.tls_mode;
        if (tls_mode == "custom_ca") {
            if (config.home_assistant.ca_cert_pem.empty()) {
                result.err = ESP_ERR_INVALID_STATE;
                result.message = "Home Assistant custom CA certificate is not configured";
                return result;
            }
            http_config.cert_pem = config.home_assistant.ca_cert_pem.c_str();
            http_config.skip_cert_common_name_check = config.home_assistant.skip_cert_common_name_check;
        } else if (tls_mode == "insecure") {
            http_config.skip_cert_common_name_check = true;
        } else {
            http_config.crt_bundle_attach = esp_crt_bundle_attach;
            http_config.skip_cert_common_name_check = config.home_assistant.skip_cert_common_name_check;
        }
        if (!target.tls_common_name.empty() && !http_config.skip_cert_common_name_check) {
            http_config.common_name = target.tls_common_name.c_str();
        }
    }

    esp_http_client_handle_t client = esp_http_client_init(&http_config);
    if (client == nullptr) {
        result.err = ESP_FAIL;
        result.message = "failed to initialize Home Assistant HTTP client";
        return result;
    }

    const std::string authorization = "Bearer " + config.home_assistant.token;
    esp_http_client_set_header(client, "Authorization", authorization.c_str());
    esp_http_client_set_header(client, "Accept", "application/json");
    if (!target.host_header.empty()) {
        esp_http_client_set_header(client, "Host", target.host_header.c_str());
    }

    if (log_request) {
        ESP_LOGI(kTag,
                 "HA request: url=%s connect=%s:%d addrType=%s connectAddress=%s hostHeader=%s tlsCommonName=%s",
                 target.url.c_str(),
                 target.connect_host.empty() ? "(unknown)" : target.connect_host.c_str(),
                 target.connect_port,
                 http_addr_type_label(target.addr_type),
                 target.uses_connect_address ? "yes" : "no",
                 target.host_header.empty() ? "(default)" : target.host_header.c_str(),
                 target.tls_common_name.empty() ? "(default)" : target.tls_common_name.c_str());
    }

    result.err = esp_http_client_perform(client);
    result.status = esp_http_client_get_status_code(client);
    result.body = std::move(capture.body);
    result.socket_errno = esp_http_client_get_errno(client);
    result.esp_tls_error = esp_http_client_get_and_clear_last_tls_error(client,
                                                                        &result.tls_code,
                                                                        &result.tls_flags);
    if (capture.overflow) {
        result.err = ESP_ERR_NO_MEM;
        result.message = "Home Assistant response is too large";
    } else if (result.err != ESP_OK) {
        result.message = esp_err_to_name(result.err);
        if (result.socket_errno != 0) {
            result.message += " socket errno ";
            result.message += std::to_string(result.socket_errno);
            result.message += " (";
            result.message += std::strerror(result.socket_errno);
            result.message += ")";
        } else if (result.esp_tls_error != ESP_OK) {
            result.message += " tls ";
            result.message += esp_err_to_name(result.esp_tls_error);
        }
    } else if (result.status < 200 || result.status >= 300) {
        result.message = "Home Assistant returned HTTP " + std::to_string(result.status);
    } else {
        result.message = "connected";
    }

    esp_http_client_cleanup(client);
    return result;
}

HaHttpResult ha_rest_post_json(const zigbee_mirror::BridgeConfig &config,
                               const char *path,
                               const std::string &request_body,
                               size_t max_response_bytes,
                               uint32_t timeout_ms = kHaServiceHttpTimeoutMs)
{
    HaHttpResult result;
    if (!ha_config_ready(config)) {
        result.err = ESP_ERR_INVALID_STATE;
        result.message = "Home Assistant URL or token is not configured";
        return result;
    }

    const HaRequestTarget target = ha_request_target(config, path);
    result.request_url = target.url;
    result.host_header = target.host_header;
    result.tls_common_name = target.tls_common_name;
    result.connect_host = target.connect_host;
    result.connect_port = target.connect_port;
    result.addr_type = http_addr_type_label(target.addr_type);
    result.uses_connect_address = target.uses_connect_address;
    if (!target.valid) {
        result.err = ESP_ERR_INVALID_ARG;
        result.message = target.error;
        return result;
    }

    HaHttpCapture capture;
    capture.max_size = max_response_bytes;

    esp_http_client_config_t http_config = {};
    http_config.url = target.url.c_str();
    http_config.timeout_ms = timeout_ms;
    http_config.event_handler = ha_http_event_handler;
    http_config.user_data = &capture;
    http_config.buffer_size = 2048;
    http_config.buffer_size_tx = 1024;
    http_config.addr_type = target.addr_type;

    if (is_https_url(target.url)) {
        const std::string tls_mode = config.home_assistant.tls_mode.empty() ? "system" : config.home_assistant.tls_mode;
        if (tls_mode == "custom_ca") {
            if (config.home_assistant.ca_cert_pem.empty()) {
                result.err = ESP_ERR_INVALID_STATE;
                result.message = "Home Assistant custom CA certificate is not configured";
                return result;
            }
            http_config.cert_pem = config.home_assistant.ca_cert_pem.c_str();
            http_config.skip_cert_common_name_check = config.home_assistant.skip_cert_common_name_check;
        } else if (tls_mode == "insecure") {
            http_config.skip_cert_common_name_check = true;
        } else {
            http_config.crt_bundle_attach = esp_crt_bundle_attach;
            http_config.skip_cert_common_name_check = config.home_assistant.skip_cert_common_name_check;
        }
        if (!target.tls_common_name.empty() && !http_config.skip_cert_common_name_check) {
            http_config.common_name = target.tls_common_name.c_str();
        }
    }

    esp_http_client_handle_t client = esp_http_client_init(&http_config);
    if (client == nullptr) {
        result.err = ESP_FAIL;
        result.message = "failed to initialize Home Assistant HTTP client";
        return result;
    }

    const std::string authorization = "Bearer " + config.home_assistant.token;
    esp_http_client_set_method(client, HTTP_METHOD_POST);
    esp_http_client_set_header(client, "Authorization", authorization.c_str());
    esp_http_client_set_header(client, "Accept", "application/json");
    esp_http_client_set_header(client, "Content-Type", "application/json");
    if (!target.host_header.empty()) {
        esp_http_client_set_header(client, "Host", target.host_header.c_str());
    }
    esp_http_client_set_post_field(client, request_body.c_str(), static_cast<int>(request_body.size()));

    ESP_LOGI(kTag,
             "HA service request: url=%s connect=%s:%d addrType=%s connectAddress=%s hostHeader=%s tlsCommonName=%s body=%s",
             target.url.c_str(),
             target.connect_host.empty() ? "(unknown)" : target.connect_host.c_str(),
             target.connect_port,
             http_addr_type_label(target.addr_type),
             target.uses_connect_address ? "yes" : "no",
             target.host_header.empty() ? "(default)" : target.host_header.c_str(),
             target.tls_common_name.empty() ? "(default)" : target.tls_common_name.c_str(),
             request_body.c_str());

    result.err = esp_http_client_perform(client);
    result.status = esp_http_client_get_status_code(client);
    result.body = std::move(capture.body);
    result.socket_errno = esp_http_client_get_errno(client);
    result.esp_tls_error = esp_http_client_get_and_clear_last_tls_error(client,
                                                                        &result.tls_code,
                                                                        &result.tls_flags);
    if (capture.overflow) {
        result.err = ESP_ERR_NO_MEM;
        result.message = "Home Assistant response is too large";
    } else if (result.err != ESP_OK) {
        result.message = esp_err_to_name(result.err);
        if (result.socket_errno != 0) {
            result.message += " socket errno ";
            result.message += std::to_string(result.socket_errno);
            result.message += " (";
            result.message += std::strerror(result.socket_errno);
            result.message += ")";
        } else if (result.esp_tls_error != ESP_OK) {
            result.message += " tls ";
            result.message += esp_err_to_name(result.esp_tls_error);
        }
    } else if (result.status < 200 || result.status >= 300) {
        result.message = "Home Assistant returned HTTP " + std::to_string(result.status);
    } else {
        result.message = "Home Assistant service called";
    }

    esp_http_client_cleanup(client);
    return result;
}

std::string ha_service_path(const zigbee_mirror::HaServiceCall &call)
{
    return "/api/services/" + call.domain + "/" + call.service;
}

std::string ha_service_body(const zigbee_mirror::HaServiceCall &call)
{
    std::string body = "{\"entity_id\":\"";
    body += zigbee_mirror::json_escape(call.entity_id);
    body += "\"";
    if (call.brightness.has_value()) {
        body += ",\"brightness\":";
        body += std::to_string(static_cast<unsigned>(*call.brightness));
    }
    body += "}";
    return body;
}

HaHttpResult ha_call_service(const zigbee_mirror::BridgeConfig &config,
                             const zigbee_mirror::HaServiceCall &call)
{
    const std::string path = ha_service_path(call);
    const std::string body = ha_service_body(call);
    return ha_rest_post_json(config, path.c_str(), body, kSmallJsonBodyLimit, kHaServiceHttpTimeoutMs);
}

HaStateFetchResult ha_fetch_mapped_state(const zigbee_mirror::BridgeConfig &config,
                                         const std::string &entity_id)
{
    HaStateFetchResult result;
    if (entity_id.empty()) {
        result.http.err = ESP_ERR_INVALID_ARG;
        result.http.message = "mapped entity_id is empty";
        return result;
    }

    const std::string path = "/api/states/" + entity_id;
    result.http = ha_rest_get(config,
                              path.c_str(),
                              kHaStateHttpMaxResponseBytes,
                              kHaStateHttpTimeoutMs,
                              false);
    if (result.http.err != ESP_OK || result.http.status < 200 || result.http.status >= 300) {
        return result;
    }

    zigbee_mirror::HaEntityInfo entity;
    bool matched = false;
    std::string error;
    if (!zigbee_mirror::parse_ha_state_object_json(result.http.body,
                                                   zigbee_mirror::EntityDomain::Unknown,
                                                   &entity,
                                                   &matched,
                                                   &error)) {
        result.http.err = ESP_FAIL;
        result.http.message = error.empty() ? "failed to parse Home Assistant state" : error;
        return result;
    }
    if (!matched || entity.entity_id != entity_id) {
        result.http.err = ESP_ERR_NOT_FOUND;
        result.http.message = "Home Assistant state entity does not match mapping";
        return result;
    }

    result.state.entity_id = entity.entity_id;
    result.state.state = entity.state;
    result.matched = true;
    result.http.message = "Home Assistant entity state loaded";
    return result;
}

HaEntitiesFetchResult ha_fetch_entities(const zigbee_mirror::BridgeConfig &config,
                                        zigbee_mirror::EntityDomain filter_domain)
{
    HaEntitiesFetchResult result;
    if (!ha_config_ready(config)) {
        result.http.err = ESP_ERR_INVALID_STATE;
        result.http.message = "Home Assistant URL or token is not configured";
        return result;
    }

    const HaRequestTarget target = ha_request_target(config, "/api/states");
    result.http.request_url = target.url;
    result.http.host_header = target.host_header;
    result.http.tls_common_name = target.tls_common_name;
    result.http.connect_host = target.connect_host;
    result.http.connect_port = target.connect_port;
    result.http.addr_type = http_addr_type_label(target.addr_type);
    result.http.uses_connect_address = target.uses_connect_address;
    if (!target.valid) {
        result.http.err = ESP_ERR_INVALID_ARG;
        result.http.message = target.error;
        return result;
    }

    HaEntitiesStreamCapture capture;
    capture.filter_domain = filter_domain;
    capture.entities = &result.entities;
    capture.object_json.reserve(2048);

    esp_http_client_config_t http_config = {};
    http_config.url = target.url.c_str();
    http_config.timeout_ms = kHaEntitiesHttpTimeoutMs;
    http_config.event_handler = ha_entities_http_event_handler;
    http_config.user_data = &capture;
    http_config.buffer_size = 2048;
    http_config.buffer_size_tx = 1024;
    http_config.addr_type = target.addr_type;

    if (is_https_url(target.url)) {
        const std::string tls_mode = config.home_assistant.tls_mode.empty() ? "system" : config.home_assistant.tls_mode;
        if (tls_mode == "custom_ca") {
            if (config.home_assistant.ca_cert_pem.empty()) {
                result.http.err = ESP_ERR_INVALID_STATE;
                result.http.message = "Home Assistant custom CA certificate is not configured";
                return result;
            }
            http_config.cert_pem = config.home_assistant.ca_cert_pem.c_str();
            http_config.skip_cert_common_name_check = config.home_assistant.skip_cert_common_name_check;
        } else if (tls_mode == "insecure") {
            http_config.skip_cert_common_name_check = true;
        } else {
            http_config.crt_bundle_attach = esp_crt_bundle_attach;
            http_config.skip_cert_common_name_check = config.home_assistant.skip_cert_common_name_check;
        }
        if (!target.tls_common_name.empty() && !http_config.skip_cert_common_name_check) {
            http_config.common_name = target.tls_common_name.c_str();
        }
    }

    esp_http_client_handle_t client = esp_http_client_init(&http_config);
    if (client == nullptr) {
        result.http.err = ESP_FAIL;
        result.http.message = "failed to initialize Home Assistant HTTP client";
        return result;
    }

    const std::string authorization = "Bearer " + config.home_assistant.token;
    esp_http_client_set_header(client, "Authorization", authorization.c_str());
    esp_http_client_set_header(client, "Accept", "application/json");
    if (!target.host_header.empty()) {
        esp_http_client_set_header(client, "Host", target.host_header.c_str());
    }

    ESP_LOGI(kTag,
             "HA entities request: url=%s connect=%s:%d addrType=%s connectAddress=%s hostHeader=%s tlsCommonName=%s",
             target.url.c_str(),
             target.connect_host.empty() ? "(unknown)" : target.connect_host.c_str(),
             target.connect_port,
             http_addr_type_label(target.addr_type),
             target.uses_connect_address ? "yes" : "no",
             target.host_header.empty() ? "(default)" : target.host_header.c_str(),
             target.tls_common_name.empty() ? "(default)" : target.tls_common_name.c_str());

    result.http.err = esp_http_client_perform(client);
    result.http.status = esp_http_client_get_status_code(client);
    result.http.socket_errno = esp_http_client_get_errno(client);
    result.http.esp_tls_error = esp_http_client_get_and_clear_last_tls_error(client,
                                                                             &result.http.tls_code,
                                                                             &result.http.tls_flags);
    result.source_bytes = capture.source_bytes;
    result.parsed_objects = capture.parsed_objects;
    result.matched_objects = capture.matched_objects;

    if (result.http.status != 0 && (result.http.status < 200 || result.http.status >= 300)) {
        result.http.message = "Home Assistant returned HTTP " + std::to_string(result.http.status);
    } else if (capture.failed) {
        result.http.err = ESP_FAIL;
        result.http.message = capture.error.empty() ? "Home Assistant states stream failed" : capture.error;
    } else if (result.http.err != ESP_OK) {
        result.http.message = esp_err_to_name(result.http.err);
        if (result.http.socket_errno != 0) {
            result.http.message += " socket errno ";
            result.http.message += std::to_string(result.http.socket_errno);
            result.http.message += " (";
            result.http.message += std::strerror(result.http.socket_errno);
            result.http.message += ")";
        } else if (result.http.esp_tls_error != ESP_OK) {
            result.http.message += " tls ";
            result.http.message += esp_err_to_name(result.http.esp_tls_error);
        }
    } else if (!capture.complete) {
        result.http.err = ESP_FAIL;
        result.http.message = capture.array_started
                                  ? "Home Assistant states response ended before JSON array was complete"
                                  : "Home Assistant states response was empty";
    } else {
        result.http.message = "Home Assistant entities loaded";
    }

    ESP_LOGI(kTag,
             "HA entities result: err=%s status=%d sourceBytes=%u parsed=%u matched=%u message=%s",
             esp_err_to_name(result.http.err),
             result.http.status,
             static_cast<unsigned>(result.source_bytes),
             static_cast<unsigned>(result.parsed_objects),
             static_cast<unsigned>(result.matched_objects),
             result.http.message.c_str());

    esp_http_client_cleanup(client);
    return result;
}

std::string ha_connect_test_response_json(const HaHttpResult &result, bool configured)
{
    const bool connected = configured && result.err == ESP_OK && result.status >= 200 && result.status < 300;
    const std::string host_header = result.host_header.empty() ? "null" : "\"" + zigbee_mirror::json_escape(result.host_header) + "\"";
    const std::string tls_common_name = result.tls_common_name.empty()
                                            ? "null"
                                            : "\"" + zigbee_mirror::json_escape(result.tls_common_name) + "\"";
    const std::string connect_host = result.connect_host.empty()
                                         ? "null"
                                         : "\"" + zigbee_mirror::json_escape(result.connect_host) + "\"";
    const std::string socket_error = result.socket_errno == 0
                                         ? "null"
                                         : "\"" + zigbee_mirror::json_escape(std::strerror(result.socket_errno)) + "\"";
    const std::string esp_tls_error_name = result.esp_tls_error == ESP_OK
                                               ? "null"
                                               : "\"" + zigbee_mirror::json_escape(esp_err_to_name(result.esp_tls_error)) + "\"";
    return std::string("{\"ok\":true,"
                       "\"configured\":") +
           (configured ? "true" : "false") +
           ",\"connected\":" + (connected ? "true" : "false") +
           ",\"status\":" + std::to_string(result.status) +
           ",\"bodyBytes\":" + std::to_string(result.body.size()) +
           ",\"request\":{\"url\":\"" + zigbee_mirror::json_escape(result.request_url) +
           "\",\"usesConnectAddress\":" + (result.uses_connect_address ? "true" : "false") +
           ",\"hostHeader\":" + host_header +
           ",\"tlsCommonName\":" + tls_common_name +
           ",\"connectHost\":" + connect_host +
           ",\"connectPort\":" + std::to_string(result.connect_port) +
           ",\"addrType\":\"" + zigbee_mirror::json_escape(result.addr_type) + "\"}" +
           ",\"transport\":{\"socketErrno\":" + std::to_string(result.socket_errno) +
           ",\"socketError\":" + socket_error +
           ",\"espTlsError\":" + std::to_string(result.esp_tls_error) +
           ",\"espTlsErrorName\":" + esp_tls_error_name +
           ",\"tlsCode\":" + std::to_string(result.tls_code) +
           ",\"tlsFlags\":" + std::to_string(result.tls_flags) + "}" +
           ",\"message\":\"" + zigbee_mirror::json_escape(result.message) + "\"}";
}

bool read_query_value(httpd_req_t *req, const char *key, std::string *value)
{
    size_t query_len = httpd_req_get_url_query_len(req);
    if (query_len == 0) {
        return false;
    }

    std::vector<char> query(query_len + 1);
    if (httpd_req_get_url_query_str(req, query.data(), query.size()) != ESP_OK) {
        return false;
    }

    char out[64] = {};
    if (httpd_query_key_value(query.data(), key, out, sizeof(out)) != ESP_OK) {
        return false;
    }

    *value = out;
    return true;
}

std::string read_p4_usb_mode()
{
    nvs_handle_t handle = 0;
    esp_err_t err = nvs_open(kUsbModeNvsNamespace, NVS_READONLY, &handle);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        return kUsbModeDeviceSerialJtag;
    }
    if (err != ESP_OK) {
        ESP_LOGW(kTag, "failed to open USB mode NVS namespace: %s", esp_err_to_name(err));
        return kUsbModeDeviceSerialJtag;
    }

    size_t value_len = 0;
    err = nvs_get_str(handle, kUsbModeNvsKey, nullptr, &value_len);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        nvs_close(handle);
        return kUsbModeDeviceSerialJtag;
    }
    if (err != ESP_OK || value_len == 0) {
        nvs_close(handle);
        ESP_LOGW(kTag, "failed to read USB mode: %s", esp_err_to_name(err));
        return kUsbModeDeviceSerialJtag;
    }

    std::vector<char> value(value_len);
    err = nvs_get_str(handle, kUsbModeNvsKey, value.data(), &value_len);
    nvs_close(handle);
    if (err != ESP_OK) {
        ESP_LOGW(kTag, "failed to read USB mode value: %s", esp_err_to_name(err));
        return kUsbModeDeviceSerialJtag;
    }

    const std::string mode(value.data());
    if (!is_supported_usb_mode(mode)) {
        ESP_LOGW(kTag, "unsupported USB mode stored in NVS: %s", mode.c_str());
        return kUsbModeDeviceSerialJtag;
    }

    return mode;
}

esp_err_t write_p4_usb_mode(const std::string &mode)
{
    nvs_handle_t handle = 0;
    esp_err_t err = nvs_open(kUsbModeNvsNamespace, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "failed to open USB mode NVS namespace for writing: %s", esp_err_to_name(err));
        return err;
    }

    err = nvs_set_str(handle, kUsbModeNvsKey, mode.c_str());
    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }
    nvs_close(handle);

    if (err != ESP_OK) {
        ESP_LOGE(kTag, "failed to store USB mode: %s", esp_err_to_name(err));
    }

    return err;
}

std::string read_h2_link_transport()
{
    nvs_handle_t handle = 0;
    esp_err_t err = nvs_open(kH2LinkNvsNamespace, NVS_READONLY, &handle);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        return kH2LinkTransportUartGpio;
    }
    if (err != ESP_OK) {
        ESP_LOGW(kTag, "failed to open H2 link NVS namespace: %s", esp_err_to_name(err));
        return kH2LinkTransportUartGpio;
    }

    size_t value_len = 0;
    err = nvs_get_str(handle, kH2LinkTransportNvsKey, nullptr, &value_len);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        nvs_close(handle);
        return kH2LinkTransportUartGpio;
    }
    if (err != ESP_OK || value_len == 0) {
        nvs_close(handle);
        ESP_LOGW(kTag, "failed to read H2 link transport: %s", esp_err_to_name(err));
        return kH2LinkTransportUartGpio;
    }

    std::vector<char> value(value_len);
    err = nvs_get_str(handle, kH2LinkTransportNvsKey, value.data(), &value_len);
    nvs_close(handle);
    if (err != ESP_OK) {
        ESP_LOGW(kTag, "failed to read H2 link transport value: %s", esp_err_to_name(err));
        return kH2LinkTransportUartGpio;
    }

    const std::string transport(value.data());
    if (!is_supported_h2_link_transport(transport)) {
        ESP_LOGW(kTag, "unsupported H2 link transport stored in NVS: %s", transport.c_str());
        return kH2LinkTransportUartGpio;
    }

    return transport;
}

esp_err_t write_h2_link_transport(const std::string &transport)
{
    const H2LinkTransportDescriptor *descriptor = find_h2_link_transport(transport);
    if (descriptor == nullptr) {
        return ESP_ERR_INVALID_ARG;
    }

    nvs_handle_t handle = 0;
    esp_err_t err = nvs_open(kH2LinkNvsNamespace, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "failed to open H2 link NVS namespace for writing: %s", esp_err_to_name(err));
        return err;
    }

    err = nvs_set_str(handle, kH2LinkTransportNvsKey, transport.c_str());
    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }
    nvs_close(handle);

    if (err != ESP_OK) {
        ESP_LOGE(kTag, "failed to store H2 link transport: %s", esp_err_to_name(err));
        return err;
    }

    return write_p4_usb_mode(descriptor->p4_usb_mode);
}

std::string usb_mode_to_json(const std::string &mode)
{
    std::string body = "{\"mode\":\"";
    body += zigbee_mirror::json_escape(mode);
    body += "\",\"activeMode\":\"";
    body += zigbee_mirror::json_escape(g_usb.active_mode);
    body += "\",\"requiresRestart\":";
    body += ((mode == g_usb.active_mode) ? "false" : "true");
    body += ",\"hostInstalled\":";
    body += (g_usb.host_installed ? "true" : "false");
    body += ",\"supportedModes\":";
    body += supported_usb_modes_to_json();
    body += "}";
    return body;
}

std::string h2_uart_config_to_json()
{
    std::string body = "{\"installed\":";
    body += g_h2_uart.installed ? "true" : "false";
    body += ",\"port\":";
    body += std::to_string(ZM_H2_UART_PORT);
    body += ",\"txGpio\":";
    body += std::to_string(ZM_H2_UART_TX_GPIO);
    body += ",\"rxGpio\":";
    body += std::to_string(ZM_H2_UART_RX_GPIO);
    body += ",\"baud\":";
    body += std::to_string(g_h2_uart.active_baud);
    body += ",\"activeBaud\":";
    body += std::to_string(g_h2_uart.active_baud);
    body += ",\"configuredBaud\":";
    body += std::to_string(ZM_H2_UART_BAUD);
    body += ",\"autotuneBauds\":[";
    bool first_baud = true;
    for (size_t i = 0; i < sizeof(kH2UartBaudCandidates) / sizeof(kH2UartBaudCandidates[0]); ++i) {
        const int baud = kH2UartBaudCandidates[i];
        bool duplicate = false;
        for (size_t j = 0; j < i; ++j) {
            if (kH2UartBaudCandidates[j] == baud) {
                duplicate = true;
                break;
            }
        }
        if (duplicate) {
            continue;
        }
        if (!first_baud) {
            body += ",";
        }
        first_baud = false;
        body += std::to_string(baud);
    }
    body += "]";
    body += ",\"rxBufferSize\":";
    body += std::to_string(ZM_H2_UART_RX_BUFFER_SIZE);
    body += ",\"txBufferSize\":";
    body += std::to_string(ZM_H2_UART_TX_BUFFER_SIZE);
    body += ",\"lastError\":\"";
    body += esp_err_to_name(g_h2_uart.last_error);
    body += "\"}";
    return body;
}

std::string h2_link_config_to_json(const std::string &transport)
{
    const H2LinkTransportDescriptor *descriptor = find_h2_link_transport(transport);
    const std::string desired_usb_mode = descriptor != nullptr ? descriptor->p4_usb_mode : kUsbModeDeviceSerialJtag;
    const bool restart_required = desired_usb_mode != g_usb.active_mode;
    const bool flash_supported = descriptor != nullptr &&
                                 descriptor->firmware_flash_supported &&
                                 !restart_required &&
                                 transport == kH2LinkTransportUartGpio &&
                                 g_h2_uart.installed;

    std::string body = "{\"transport\":\"";
    body += zigbee_mirror::json_escape(transport);
    body += "\",\"activeTransport\":\"";
    body += restart_required ? "pending_restart" : zigbee_mirror::json_escape(transport);
    body += "\",\"requiresRestart\":";
    body += restart_required ? "true" : "false";
    body += ",\"p4UsbMode\":\"";
    body += zigbee_mirror::json_escape(read_p4_usb_mode());
    body += "\",\"p4UsbActiveMode\":\"";
    body += zigbee_mirror::json_escape(g_usb.active_mode);
    body += "\",\"usbHostInstalled\":";
    body += g_usb.host_installed ? "true" : "false";
    body += ",\"firmwareFlashSupported\":";
    body += flash_supported ? "true" : "false";
    body += ",\"firmwareEndpoint\":\"/api/firmware/h2\"";
    body += ",\"uart\":";
    body += h2_uart_config_to_json();
    body += ",\"supportedTransports\":";
    body += supported_h2_link_transports_to_json();
    body += "}";
    return body;
}

std::string hex_u16(uint16_t value)
{
    char buffer[7] = {};
    std::snprintf(buffer, sizeof(buffer), "0x%04x", static_cast<unsigned>(value));
    return buffer;
}

std::string bytes_to_hex(const uint8_t *data, size_t length, size_t max_length = 64)
{
    constexpr char kHex[] = "0123456789abcdef";
    const size_t count = std::min(length, max_length);
    std::string out;
    out.reserve(count * 3 + (length > max_length ? 3 : 0));
    for (size_t i = 0; i < count; ++i) {
        if (i != 0) {
            out.push_back(' ');
        }
        out.push_back(kHex[(data[i] >> 4) & 0x0f]);
        out.push_back(kHex[data[i] & 0x0f]);
    }
    if (length > max_length) {
        out += " ...";
    }
    return out;
}

const char *usb_speed_to_string(usb_speed_t speed)
{
    switch (speed) {
    case USB_SPEED_LOW:
        return "low";
    case USB_SPEED_FULL:
        return "full";
    case USB_SPEED_HIGH:
        return "high";
    default:
        return "unknown";
    }
}

std::string usb_string_descriptor_to_utf8(const usb_str_desc_t *descriptor)
{
    if (descriptor == nullptr || descriptor->bLength <= USB_STR_DESC_SIZE) {
        return "";
    }

    const size_t char_count = (descriptor->bLength - USB_STR_DESC_SIZE) / sizeof(uint16_t);
    std::string value;
    value.reserve(char_count);

    for (size_t i = 0; i < char_count; ++i) {
        const uint16_t codepoint = descriptor->wData[i];
        if (codepoint >= 0x20 && codepoint <= 0x7e) {
            value.push_back(static_cast<char>(codepoint));
        } else if (codepoint != 0) {
            value.push_back('?');
        }
    }

    return value;
}

std::string json_nullable_string(const std::string &value)
{
    if (value.empty()) {
        return "null";
    }

    return "\"" + zigbee_mirror::json_escape(value) + "\"";
}

std::string usb_device_open_error_to_json(uint8_t address, esp_err_t err)
{
    std::string body = "{\"address\":";
    body += std::to_string(static_cast<unsigned>(address));
    body += ",\"openError\":\"";
    body += esp_err_to_name(err);
    body += "\"}";
    return body;
}

std::string usb_device_to_json(usb_device_handle_t device, uint8_t address)
{
    usb_device_info_t info = {};
    const usb_device_desc_t *device_desc = nullptr;
    const usb_config_desc_t *config_desc = nullptr;

    const esp_err_t info_err = usb_host_device_info(device, &info);
    const esp_err_t device_desc_err = usb_host_get_device_descriptor(device, &device_desc);
    const esp_err_t config_desc_err = usb_host_get_active_config_descriptor(device, &config_desc);

    std::string body = "{\"address\":";
    body += std::to_string(static_cast<unsigned>(info_err == ESP_OK ? info.dev_addr : address));

    if (info_err == ESP_OK) {
        body += ",\"speed\":\"";
        body += usb_speed_to_string(info.speed);
        body += "\",\"maxPacketSize0\":";
        body += std::to_string(static_cast<unsigned>(info.bMaxPacketSize0));
        body += ",\"configurationValue\":";
        body += std::to_string(static_cast<unsigned>(info.bConfigurationValue));
        body += ",\"manufacturer\":";
        body += json_nullable_string(usb_string_descriptor_to_utf8(info.str_desc_manufacturer));
        body += ",\"product\":";
        body += json_nullable_string(usb_string_descriptor_to_utf8(info.str_desc_product));
        body += ",\"serialNumber\":";
        body += json_nullable_string(usb_string_descriptor_to_utf8(info.str_desc_serial_num));
    } else {
        body += ",\"infoError\":\"";
        body += esp_err_to_name(info_err);
        body += "\"";
    }

    if (device_desc != nullptr && device_desc_err == ESP_OK) {
        body += ",\"vid\":\"";
        body += hex_u16(device_desc->idVendor);
        body += "\",\"pid\":\"";
        body += hex_u16(device_desc->idProduct);
        body += "\",\"bcdUSB\":\"";
        body += hex_u16(device_desc->bcdUSB);
        body += "\",\"bcdDevice\":\"";
        body += hex_u16(device_desc->bcdDevice);
        body += "\",\"deviceClass\":";
        body += std::to_string(static_cast<unsigned>(device_desc->bDeviceClass));
        body += ",\"deviceSubClass\":";
        body += std::to_string(static_cast<unsigned>(device_desc->bDeviceSubClass));
        body += ",\"deviceProtocol\":";
        body += std::to_string(static_cast<unsigned>(device_desc->bDeviceProtocol));
        body += ",\"numConfigurations\":";
        body += std::to_string(static_cast<unsigned>(device_desc->bNumConfigurations));
    } else {
        body += ",\"deviceDescriptorError\":\"";
        body += esp_err_to_name(device_desc_err);
        body += "\"";
    }

    if (config_desc != nullptr && config_desc_err == ESP_OK) {
        body += ",\"numInterfaces\":";
        body += std::to_string(static_cast<unsigned>(config_desc->bNumInterfaces));
        body += ",\"configurationTotalLength\":";
        body += std::to_string(static_cast<unsigned>(config_desc->wTotalLength));
        body += ",\"maxPowerMa\":";
        body += std::to_string(static_cast<unsigned>(config_desc->bMaxPower) * 2U);
    } else {
        body += ",\"configDescriptorError\":\"";
        body += esp_err_to_name(config_desc_err);
        body += "\"";
    }

    body += "}";
    return body;
}

esp_err_t read_request_body(httpd_req_t *req, size_t max_size, std::string *body)
{
    const size_t content_len = req->content_len;
    if (content_len > max_size) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "request body too large");
        return ESP_FAIL;
    }

    body->clear();
    body->resize(content_len);

    size_t received = 0;
    uint8_t timeout_count = 0;
    while (received < content_len) {
        const int chunk = httpd_req_recv(req, &(*body)[received], content_len - received);
        if (chunk <= 0) {
            if (chunk == HTTPD_SOCK_ERR_TIMEOUT) {
                ++timeout_count;
                if (timeout_count < kHttpRecvTimeoutLimit) {
                    continue;
                }
            }

            httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "failed to read request body");
            return ESP_FAIL;
        }

        timeout_count = 0;
        received += static_cast<size_t>(chunk);
    }

    return ESP_OK;
}

bool extract_json_string_field(const std::string &json, const char *field, std::string *value)
{
    const std::string key = "\"" + std::string(field) + "\"";
    size_t pos = json.find(key);
    if (pos == std::string::npos) {
        return false;
    }

    pos = json.find(':', pos + key.size());
    if (pos == std::string::npos) {
        return false;
    }

    ++pos;
    while (pos < json.size() &&
           (json[pos] == ' ' || json[pos] == '\n' || json[pos] == '\r' || json[pos] == '\t')) {
        ++pos;
    }

    if (pos >= json.size() || json[pos] != '"') {
        return false;
    }

    ++pos;
    std::string out;
    while (pos < json.size()) {
        const char ch = json[pos++];
        if (ch == '"') {
            *value = out;
            return true;
        }

        if (ch != '\\') {
            out.push_back(ch);
            continue;
        }

        if (pos >= json.size()) {
            return false;
        }

        const char escaped = json[pos++];
        switch (escaped) {
        case '"':
        case '\\':
        case '/':
            out.push_back(escaped);
            break;
        case 'b':
            out.push_back('\b');
            break;
        case 'f':
            out.push_back('\f');
            break;
        case 'n':
            out.push_back('\n');
            break;
        case 'r':
            out.push_back('\r');
            break;
        case 't':
            out.push_back('\t');
            break;
        default:
            return false;
        }
    }

    return false;
}

void usb_host_event_task(void *arg)
{
    (void)arg;
    ESP_LOGI(kTag, "USB host event task started");

    while (true) {
        uint32_t event_flags = 0;
        const esp_err_t err = usb_host_lib_handle_events(pdMS_TO_TICKS(1000), &event_flags);
        if (err == ESP_OK || err == ESP_ERR_TIMEOUT) {
            continue;
        }

        if (err == ESP_ERR_INVALID_STATE) {
            ESP_LOGW(kTag, "USB host event task stopping: host library is not installed");
            break;
        }

        ESP_LOGW(kTag, "USB host event handling failed: %s", esp_err_to_name(err));
    }

    g_usb.host_event_task = nullptr;
    vTaskDelete(nullptr);
}

void usb_diag_client_event_cb(const usb_host_client_event_msg_t *event_msg, void *arg)
{
    (void)event_msg;
    (void)arg;
}

esp_err_t initialise_p4_usb_runtime()
{
    const std::string mode = read_p4_usb_mode();
    g_usb.active_mode = mode;

    if (mode == kUsbModeDeviceSerialJtag) {
        ESP_LOGI(kTag, "P4 USB mode: USB Serial/JTAG device");
        return ESP_OK;
    }

    if (mode != kUsbModeHostH2SerialJtag) {
        ESP_LOGW(kTag, "unsupported P4 USB mode at runtime: %s", mode.c_str());
        g_usb.active_mode = kUsbModeDeviceSerialJtag;
        return ESP_ERR_INVALID_ARG;
    }

    usb_host_config_t host_config = {};
    host_config.skip_phy_setup = false;
    host_config.root_port_unpowered = false;
    host_config.intr_flags = ESP_INTR_FLAG_LEVEL1;
    host_config.peripheral_map = 0;

    esp_err_t err = usb_host_install(&host_config);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "USB host install failed: %s", esp_err_to_name(err));
        g_usb.host_installed = false;
        return err;
    }

    g_usb.host_installed = true;

    if (xTaskCreate(usb_host_event_task,
                    "usb_host_events",
                    kUsbHostEventTaskStackSize,
                    nullptr,
                    tskIDLE_PRIORITY + 2,
                    &g_usb.host_event_task) != pdPASS) {
        ESP_LOGE(kTag, "failed to start USB host event task");
        usb_host_uninstall();
        g_usb.host_installed = false;
        g_usb.active_mode = kUsbModeDeviceSerialJtag;
        return ESP_ERR_NO_MEM;
    }

    ESP_LOGI(kTag, "P4 USB mode: H2 USB host");
    return ESP_OK;
}

esp_err_t initialise_h2_uart_runtime()
{
    const std::string transport = read_h2_link_transport();
    if (transport != kH2LinkTransportUartGpio) {
        ESP_LOGI(kTag, "H2 UART runtime inactive: transport=%s", transport.c_str());
        g_h2_uart.installed = false;
        g_h2_uart.last_error = ESP_OK;
        return ESP_OK;
    }

    g_h2_uart.active_baud = ZM_H2_UART_BAUD;

    uart_config_t uart_config = {};
    uart_config.baud_rate = g_h2_uart.active_baud;
    uart_config.data_bits = UART_DATA_8_BITS;
    uart_config.parity = UART_PARITY_DISABLE;
    uart_config.stop_bits = UART_STOP_BITS_1;
    uart_config.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
    uart_config.source_clk = UART_SCLK_DEFAULT;

    const uart_port_t port = static_cast<uart_port_t>(ZM_H2_UART_PORT);

    esp_err_t err = uart_param_config(port, &uart_config);
    if (err == ESP_OK) {
        err = uart_set_pin(port,
                           ZM_H2_UART_TX_GPIO,
                           ZM_H2_UART_RX_GPIO,
                           UART_PIN_NO_CHANGE,
                           UART_PIN_NO_CHANGE);
    }
    if (err == ESP_OK) {
        err = uart_driver_install(port,
                                  ZM_H2_UART_RX_BUFFER_SIZE,
                                  ZM_H2_UART_TX_BUFFER_SIZE,
                                  0,
                                  nullptr,
                                  0);
    }

    if (err == ESP_ERR_INVALID_STATE) {
        ESP_LOGW(kTag, "H2 UART driver already installed, keeping existing driver");
        err = ESP_OK;
    }

    g_h2_uart.last_error = err;
    g_h2_uart.installed = err == ESP_OK;
    if (err == ESP_OK && g_h2_uart.lock == nullptr) {
        g_h2_uart.lock = xSemaphoreCreateMutex();
        if (g_h2_uart.lock == nullptr) {
            g_h2_uart.installed = false;
            g_h2_uart.last_error = ESP_ERR_NO_MEM;
            ESP_LOGE(kTag, "failed to create H2 UART lock");
            return ESP_ERR_NO_MEM;
        }
    }

    if (err != ESP_OK) {
        ESP_LOGE(kTag,
                 "H2 UART init failed: port=%d tx=%d rx=%d baud=%d err=%s",
                 ZM_H2_UART_PORT,
                 ZM_H2_UART_TX_GPIO,
                 ZM_H2_UART_RX_GPIO,
                 g_h2_uart.active_baud,
                 esp_err_to_name(err));
        return err;
    }

    ESP_LOGI(kTag,
             "H2 UART ready: port=%d tx=GPIO%d rx=GPIO%d baud=%d",
             ZM_H2_UART_PORT,
             ZM_H2_UART_TX_GPIO,
             ZM_H2_UART_RX_GPIO,
             g_h2_uart.active_baud);
    return ESP_OK;
}

struct H2OtaAck {
    bool received = false;
    uint8_t command = 0;
    uint8_t result = zigbee_mirror::ota_protocol::kResultError;
    uint32_t offset = 0;
    std::string message;
};

struct H2StatusAck {
    bool received = false;
    zigbee_mirror::StatusCode code = zigbee_mirror::StatusCode::Error;
    std::string message;
};

struct H2RuntimeInfo {
    bool reachable = false;
    zigbee_mirror::ota_protocol::InfoPayload info;
    std::string message;
    H2UartQueryDiagnostics query;
};

struct H2UartLockGuard {
    bool locked = false;

    H2UartLockGuard() = default;
    H2UartLockGuard(const H2UartLockGuard &) = delete;
    H2UartLockGuard &operator=(const H2UartLockGuard &) = delete;

    ~H2UartLockGuard()
    {
        if (locked && g_h2_uart.lock != nullptr) {
            xSemaphoreGive(g_h2_uart.lock);
        }
    }

    bool take(uint32_t timeout_ms)
    {
        if (g_h2_uart.lock == nullptr) {
            return false;
        }
        locked = xSemaphoreTake(g_h2_uart.lock, pdMS_TO_TICKS(timeout_ms)) == pdTRUE;
        return locked;
    }
};

struct SemaphoreLockGuard {
    SemaphoreHandle_t semaphore = nullptr;
    bool locked = false;

    explicit SemaphoreLockGuard(SemaphoreHandle_t input)
        : semaphore(input)
    {
    }

    SemaphoreLockGuard(const SemaphoreLockGuard &) = delete;
    SemaphoreLockGuard &operator=(const SemaphoreLockGuard &) = delete;

    ~SemaphoreLockGuard()
    {
        if (locked && semaphore != nullptr) {
            xSemaphoreGive(semaphore);
        }
    }

    bool take(uint32_t timeout_ms)
    {
        if (semaphore == nullptr) {
            return false;
        }
        locked = xSemaphoreTake(semaphore, pdMS_TO_TICKS(timeout_ms)) == pdTRUE;
        return locked;
    }
};

uart_port_t h2_uart_port()
{
    return static_cast<uart_port_t>(ZM_H2_UART_PORT);
}

esp_err_t h2_uart_set_baud_rate(int baud)
{
    if (!g_h2_uart.installed) {
        return ESP_ERR_INVALID_STATE;
    }
    if (baud <= 0) {
        return ESP_ERR_INVALID_ARG;
    }
    if (g_h2_uart.active_baud == baud) {
        g_h2_uart.last_error = ESP_OK;
        return ESP_OK;
    }

    uart_flush_input(h2_uart_port());
    const esp_err_t err = uart_set_baudrate(h2_uart_port(), static_cast<uint32_t>(baud));
    g_h2_uart.last_error = err;
    if (err != ESP_OK) {
        ESP_LOGW(kTag, "H2 UART baud switch failed: baud=%d err=%s", baud, esp_err_to_name(err));
        return err;
    }

    g_h2_uart.active_baud = baud;
    g_h2_uart.last_error = ESP_OK;
    ESP_LOGI(kTag, "H2 UART baud switched: baud=%d", baud);
    return ESP_OK;
}

esp_err_t h2_uart_write_frame_bytes(const std::vector<uint8_t> &frame)
{
    if (!g_h2_uart.installed) {
        return ESP_ERR_INVALID_STATE;
    }

    const int written = uart_write_bytes(h2_uart_port(),
                                         reinterpret_cast<const char *>(frame.data()),
                                         frame.size());
    if (written != static_cast<int>(frame.size())) {
        ESP_LOGE(kTag,
                 "H2 UART write failed: wanted=%u written=%d",
                 static_cast<unsigned>(frame.size()),
                 written);
        return ESP_FAIL;
    }

    return uart_wait_tx_done(h2_uart_port(), pdMS_TO_TICKS(2000));
}

std::vector<uint8_t> h2_uart_make_control_frame(uint16_t sequence, const std::vector<uint8_t> &payload)
{
    return zigbee_mirror::encode_frame({
        zigbee_mirror::FrameType::Control,
        sequence,
        payload,
    });
}

esp_err_t h2_uart_write_control_frame(uint16_t sequence, const std::vector<uint8_t> &payload)
{
    return h2_uart_write_frame_bytes(h2_uart_make_control_frame(sequence, payload));
}

uint16_t next_h2_state_report_sequence()
{
    static uint16_t state_report_sequence = 8000;
    const uint16_t sequence = state_report_sequence++;
    if (state_report_sequence < 8000) {
        state_report_sequence = 8000;
    }
    return sequence;
}

esp_err_t h2_uart_send_zigbee_state_report(const zigbee_mirror::ZigbeeReport &report)
{
    if (!g_h2_uart.installed) {
        return ESP_ERR_INVALID_STATE;
    }
    if (!report.has_onoff) {
        return ESP_ERR_NOT_SUPPORTED;
    }

    H2UartLockGuard lock;
    if (!lock.take(1000)) {
        return ESP_ERR_TIMEOUT;
    }

    const uint16_t sequence = next_h2_state_report_sequence();
    const std::vector<uint8_t> payload = zigbee_mirror::make_onoff_payload(report.endpoint_id, report.on);
    const std::vector<uint8_t> frame = zigbee_mirror::encode_frame({
        zigbee_mirror::FrameType::StateReport,
        sequence,
        payload,
    });

    const esp_err_t err = h2_uart_write_frame_bytes(frame);
    if (err == ESP_OK) {
        ESP_LOGI(kTag,
                 "H2 Zigbee state report sent: seq=%u endpoint=%u state=%s",
                 sequence,
                 static_cast<unsigned>(report.endpoint_id),
                 report.on ? "on" : "off");
    } else {
        ESP_LOGW(kTag,
                 "H2 Zigbee state report failed: seq=%u endpoint=%u state=%s err=%s",
                 sequence,
                 static_cast<unsigned>(report.endpoint_id),
                 report.on ? "on" : "off",
                 esp_err_to_name(err));
    }
    return err;
}

bool record_h2_reported_endpoint_state(const zigbee_mirror::Frame &frame)
{
    zigbee_mirror::OnOffPayload payload;
    if (!zigbee_mirror::parse_onoff_payload(frame.payload, &payload)) {
        ESP_LOGW(kTag,
                 "H2 endpoint state ignored: seq=%u type=%u unsupported payload=%u bytes",
                 frame.sequence,
                 static_cast<unsigned>(frame.type),
                 static_cast<unsigned>(frame.payload.size()));
        return false;
    }

    const int64_t received_at_us = esp_timer_get_time();
    portENTER_CRITICAL(&g_h2_reported_endpoint_state_lock);
    H2ReportedEndpointState &state = g_h2_reported_endpoint_states[payload.endpoint_id];
    state.valid = true;
    state.on = payload.on;
    state.sequence = frame.sequence;
    state.received_at_us = received_at_us;
    state.source = frame.type;
    portEXIT_CRITICAL(&g_h2_reported_endpoint_state_lock);

    ESP_LOGI(kTag,
             "H2 endpoint state reported: seq=%u endpoint=%u state=%s source=%s",
             frame.sequence,
             static_cast<unsigned>(payload.endpoint_id),
             payload.on ? "on" : "off",
             frame.type == zigbee_mirror::FrameType::ZigbeeCommand ? "zigbee_command" : "state_applied");
    mqtt_request_publish();
    return true;
}

H2ReportedEndpointState h2_reported_endpoint_state_snapshot(uint8_t endpoint_id)
{
    portENTER_CRITICAL(&g_h2_reported_endpoint_state_lock);
    const H2ReportedEndpointState state = g_h2_reported_endpoint_states[endpoint_id];
    portEXIT_CRITICAL(&g_h2_reported_endpoint_state_lock);
    return state;
}

void clear_h2_reported_endpoint_states()
{
    portENTER_CRITICAL(&g_h2_reported_endpoint_state_lock);
    for (H2ReportedEndpointState &state : g_h2_reported_endpoint_states) {
        state.valid = false;
    }
    portEXIT_CRITICAL(&g_h2_reported_endpoint_state_lock);
    mqtt_request_publish();
}

void h2_uart_enqueue_zigbee_command_frame(const zigbee_mirror::Frame &frame)
{
    zigbee_mirror::OnOffPayload payload;
    if (!zigbee_mirror::parse_onoff_payload(frame.payload, &payload)) {
        ESP_LOGW(kTag,
                 "H2 Zigbee command ignored: seq=%u unsupported payload=%u bytes",
                 frame.sequence,
                 static_cast<unsigned>(frame.payload.size()));
        return;
    }

    if (g_h2_zigbee_command_queue == nullptr) {
        ESP_LOGW(kTag,
                 "H2 Zigbee command dropped: queue is not ready seq=%u endpoint=%u state=%s",
                 frame.sequence,
                 static_cast<unsigned>(payload.endpoint_id),
                 payload.on ? "on" : "off");
        return;
    }

    H2ZigbeeCommandEvent event;
    event.sequence = frame.sequence;
    event.endpoint_id = payload.endpoint_id;
    event.on = payload.on;
    if (xQueueSend(g_h2_zigbee_command_queue, &event, 0) != pdTRUE) {
        ESP_LOGW(kTag,
                 "H2 Zigbee command queue full: seq=%u endpoint=%u state=%s",
                 frame.sequence,
                 static_cast<unsigned>(payload.endpoint_id),
                 payload.on ? "on" : "off");
        return;
    }

    ESP_LOGI(kTag,
             "H2 Zigbee command queued: seq=%u endpoint=%u state=%s",
             frame.sequence,
             static_cast<unsigned>(payload.endpoint_id),
             payload.on ? "on" : "off");
}

bool h2_uart_handle_async_frame(const zigbee_mirror::Frame &frame)
{
    if (frame.type == zigbee_mirror::FrameType::ZigbeeCommand) {
        record_h2_reported_endpoint_state(frame);
        h2_uart_enqueue_zigbee_command_frame(frame);
        return true;
    }
    if (frame.type == zigbee_mirror::FrameType::StateApplied) {
        record_h2_reported_endpoint_state(frame);
        return true;
    }
    if (frame.type == zigbee_mirror::FrameType::Status) {
        zigbee_mirror::StatusPayload status;
        if (zigbee_mirror::parse_status_payload(frame.payload, &status) &&
            status.code == zigbee_mirror::StatusCode::Booted) {
            clear_h2_reported_endpoint_states();
            ESP_LOGI(kTag, "H2 endpoint state cache cleared after H2 boot");
            return true;
        }
    }
    return false;
}

void dispatch_h2_zigbee_command_event(const H2ZigbeeCommandEvent &event)
{
    const zigbee_mirror::BridgeConfig config = read_bridge_config();

    zigbee_mirror::MirrorRegistry registry;
    std::string error;
    if (!registry.set_mappings(config.mappings, &error)) {
        ESP_LOGW(kTag,
                 "H2 Zigbee command rejected: seq=%u endpoint=%u invalid mappings: %s",
                 event.sequence,
                 static_cast<unsigned>(event.endpoint_id),
                 error.c_str());
        return;
    }

    zigbee_mirror::ZigbeeCommand command;
    command.endpoint_id = event.endpoint_id;
    command.has_onoff = true;
    command.on = event.on;

    zigbee_mirror::HaServiceCall call;
    if (!registry.command_to_ha(command, &call, &error)) {
        ESP_LOGW(kTag,
                 "H2 Zigbee command cannot map to HA service: seq=%u endpoint=%u state=%s error=%s",
                 event.sequence,
                 static_cast<unsigned>(event.endpoint_id),
                 event.on ? "on" : "off",
                 error.c_str());
        return;
    }

    ESP_LOGI(kTag,
             "H2 Zigbee command dispatch: seq=%u endpoint=%u -> %s.%s entity=%s",
             event.sequence,
             static_cast<unsigned>(event.endpoint_id),
             call.domain.c_str(),
             call.service.c_str(),
             call.entity_id.c_str());

    const HaHttpResult result = ha_call_service(config, call);
    if (result.err == ESP_OK && result.status >= 200 && result.status < 300) {
        ESP_LOGI(kTag,
                 "HA service call from H2 Zigbee command succeeded: seq=%u status=%d message=%s",
                 event.sequence,
                 result.status,
                 result.message.c_str());
    } else {
        ESP_LOGW(kTag,
                 "HA service call from H2 Zigbee command failed: seq=%u err=%s status=%d message=%s",
                 event.sequence,
                 esp_err_to_name(result.err),
                 result.status,
                 result.message.c_str());
    }
}

void h2_zigbee_command_dispatch_task(void *arg)
{
    (void)arg;

    H2ZigbeeCommandEvent event;
    while (true) {
        if (xQueueReceive(g_h2_zigbee_command_queue, &event, portMAX_DELAY) == pdTRUE) {
            dispatch_h2_zigbee_command_event(event);
        }
    }
}

void h2_uart_listener_task(void *arg)
{
    (void)arg;

    zigbee_mirror::FrameDecoder decoder;
    zigbee_mirror::Frame frame;
    uint8_t buffer[128] = {};

    while (true) {
        bool idle = false;
        if (!g_h2_uart.installed || g_h2_uart.lock == nullptr) {
            vTaskDelay(pdMS_TO_TICKS(1000));
            continue;
        }

        {
            H2UartLockGuard lock;
            if (!lock.take(100)) {
                vTaskDelay(pdMS_TO_TICKS(20));
                continue;
            }

            const int read = uart_read_bytes(h2_uart_port(),
                                             buffer,
                                             sizeof(buffer),
                                             pdMS_TO_TICKS(ZM_H2_UART_ASYNC_READ_TIMEOUT_MS));
            if (read < 0) {
                ESP_LOGW(kTag, "H2 UART listener read failed");
                continue;
            }
            if (read == 0) {
                idle = true;
            } else {
                ESP_LOGI(kTag,
                         "H2 UART async RX: %d bytes hex=%s",
                         read,
                         bytes_to_hex(buffer, static_cast<size_t>(read)).c_str());

                for (int i = 0; i < read; ++i) {
                    const zigbee_mirror::DecodeStatus status = decoder.push(buffer[i], &frame);
                    if (status == zigbee_mirror::DecodeStatus::CrcError) {
                        ESP_LOGW(kTag, "H2 UART async frame CRC error");
                        continue;
                    }
                    if (status == zigbee_mirror::DecodeStatus::ProtocolError) {
                        ESP_LOGW(kTag, "H2 UART async frame protocol error");
                        continue;
                    }
                    if (status != zigbee_mirror::DecodeStatus::FrameReady) {
                        continue;
                    }

                    if (!h2_uart_handle_async_frame(frame)) {
                        ESP_LOGW(kTag,
                                 "H2 UART async frame ignored: seq=%u type=%u payload=%u bytes",
                                 frame.sequence,
                                 static_cast<unsigned>(frame.type),
                                 static_cast<unsigned>(frame.payload.size()));
                    }
                }
            }
        }

        if (idle) {
            vTaskDelay(pdMS_TO_TICKS(ZM_H2_UART_ASYNC_IDLE_DELAY_MS));
        }
    }
}

void start_h2_zigbee_command_bridge()
{
    if (!g_h2_uart.installed) {
        ESP_LOGI(kTag, "H2 Zigbee command bridge skipped: UART runtime is not active");
        return;
    }

    if (g_h2_zigbee_command_queue == nullptr) {
        g_h2_zigbee_command_queue = xQueueCreate(kH2ZigbeeCommandQueueLength,
                                                 sizeof(H2ZigbeeCommandEvent));
        if (g_h2_zigbee_command_queue == nullptr) {
            ESP_LOGE(kTag, "failed to create H2 Zigbee command queue");
            return;
        }
    }

    if (g_h2_zigbee_command_dispatch_task == nullptr &&
        xTaskCreate(h2_zigbee_command_dispatch_task,
                    "h2_zb_cmd",
                    kH2ZigbeeCommandDispatchTaskStackSize,
                    nullptr,
                    tskIDLE_PRIORITY + 1,
                    &g_h2_zigbee_command_dispatch_task) != pdPASS) {
        ESP_LOGE(kTag, "failed to start H2 Zigbee command dispatch task");
        return;
    }

    if (g_h2_uart_listener_task == nullptr &&
        xTaskCreate(h2_uart_listener_task,
                    "h2_uart_rx",
                    kH2UartListenerTaskStackSize,
                    nullptr,
                    tskIDLE_PRIORITY + 1,
                    &g_h2_uart_listener_task) != pdPASS) {
        ESP_LOGE(kTag, "failed to start H2 UART listener task");
        return;
    }

    ESP_LOGI(kTag, "H2 Zigbee command bridge is active");
}

bool mapping_supports_onoff_state_report(const zigbee_mirror::Mapping &mapping)
{
    return mapping.domain == zigbee_mirror::EntityDomain::Switch ||
           mapping.domain == zigbee_mirror::EntityDomain::Light ||
           mapping.domain == zigbee_mirror::EntityDomain::BinarySensor;
}

bool ha_state_sync_transport_ready()
{
    return ethernet_ipv4_ready() && g_h2_uart.installed && read_h2_link_transport() == kH2LinkTransportUartGpio;
}

bool ha_state_is_available(const zigbee_mirror::HaState &state)
{
    return state.state != "unknown" && state.state != "unavailable";
}

HaStateCacheEntry *find_ha_state_cache_entry(std::vector<HaStateCacheEntry> *cache,
                                             uint8_t endpoint_id,
                                             const std::string &entity_id)
{
    if (cache == nullptr) {
        return nullptr;
    }

    for (HaStateCacheEntry &entry : *cache) {
        if (entry.endpoint_id == endpoint_id && entry.entity_id == entity_id) {
            return &entry;
        }
    }

    HaStateCacheEntry entry;
    entry.endpoint_id = endpoint_id;
    entry.entity_id = entity_id;
    cache->push_back(std::move(entry));
    return &cache->back();
}

bool sync_ha_state_to_h2(HaStateSyncContext *context,
                         const zigbee_mirror::HaState &state,
                         const char *source)
{
    if (context == nullptr) {
        return false;
    }
    if (!ha_state_sync_transport_ready()) {
        return false;
    }

    const zigbee_mirror::Mapping *mapping = context->registry.find_by_entity(state.entity_id);
    if (mapping == nullptr || !mapping_supports_onoff_state_report(*mapping)) {
        return false;
    }
    if (!ha_state_is_available(state)) {
        ESP_LOGW(kTag,
                 "%s skipped unavailable state: entity=%s state=%s",
                 source,
                 state.entity_id.c_str(),
                 state.state.c_str());
        return false;
    }

    zigbee_mirror::ZigbeeReport report;
    std::string error;
    if (!context->registry.state_to_zigbee(state, &report, &error) || !report.has_onoff) {
        ESP_LOGW(kTag,
                 "%s cannot map state to Zigbee: entity=%s state=%s error=%s",
                 source,
                 state.entity_id.c_str(),
                 state.state.c_str(),
                 error.c_str());
        return false;
    }

    SemaphoreLockGuard guard(context->lock);
    if (!guard.take(1000)) {
        ESP_LOGW(kTag,
                 "%s could not lock state cache for entity=%s",
                 source,
                 state.entity_id.c_str());
        return false;
    }

    HaStateCacheEntry *entry = find_ha_state_cache_entry(&context->cache,
                                                         report.endpoint_id,
                                                         state.entity_id);
    if (entry != nullptr && entry->valid && entry->on == report.on) {
        return false;
    }

    const esp_err_t err = h2_uart_send_zigbee_state_report(report);
    if (err != ESP_OK) {
        ESP_LOGW(kTag,
                 "%s could not send H2 report: entity=%s endpoint=%u state=%s err=%s",
                 source,
                 state.entity_id.c_str(),
                 static_cast<unsigned>(report.endpoint_id),
                 report.on ? "on" : "off",
                 esp_err_to_name(err));
        return false;
    }

    if (entry != nullptr) {
        entry->valid = true;
        entry->on = report.on;
    }
    record_ha_confirmed_endpoint_state(report.endpoint_id, report.on);
    ESP_LOGI(kTag,
             "%s synced: entity=%s endpoint=%u state=%s",
             source,
             state.entity_id.c_str(),
             static_cast<unsigned>(report.endpoint_id),
             report.on ? "on" : "off");
    return true;
}

void poll_ha_state_once(HaStateSyncContext *context, const char *source)
{
    if (context == nullptr || !ha_state_sync_transport_ready()) {
        return;
    }
    if (!ha_config_ready(context->config) || context->config.mappings.empty()) {
        return;
    }

    uint32_t sent = 0;
    uint32_t unchanged = 0;
    uint32_t skipped = 0;
    uint32_t failed = 0;

    for (const zigbee_mirror::Mapping &mapping : context->config.mappings) {
        if (!mapping_supports_onoff_state_report(mapping)) {
            ++skipped;
            continue;
        }

        const HaStateFetchResult state_result = ha_fetch_mapped_state(context->config, mapping.entity_id);
        if (state_result.http.err != ESP_OK ||
            state_result.http.status < 200 ||
            state_result.http.status >= 300 ||
            !state_result.matched) {
            ++failed;
            ESP_LOGW(kTag,
                     "%s failed: entity=%s err=%s status=%d message=%s",
                     source,
                     mapping.entity_id.c_str(),
                     esp_err_to_name(state_result.http.err),
                     state_result.http.status,
                     state_result.http.message.c_str());
            continue;
        }

        if (!ha_state_is_available(state_result.state)) {
            ++skipped;
            ESP_LOGW(kTag,
                     "%s skipped unavailable state: entity=%s state=%s",
                     source,
                     mapping.entity_id.c_str(),
                     state_result.state.state.c_str());
            continue;
        }

        if (sync_ha_state_to_h2(context, state_result.state, source)) {
            ++sent;
        } else {
            ++unchanged;
        }
    }

    if (sent > 0 || failed > 0) {
        ESP_LOGI(kTag,
                 "%s cycle: sent=%lu unchanged=%lu skipped=%lu failed=%lu",
                 source,
                 static_cast<unsigned long>(sent),
                 static_cast<unsigned long>(unchanged),
                 static_cast<unsigned long>(skipped),
                 static_cast<unsigned long>(failed));
    }
}

constexpr uint32_t kHaWsSubscribeStateChangedId = 1;

void ha_ws_context_set_connected(HaStateSyncContext *context, bool connected)
{
    if (context == nullptr) {
        return;
    }
    SemaphoreLockGuard guard(context->lock);
    if (!guard.take(1000)) {
        return;
    }
    context->ws_connected = connected;
    if (!connected) {
        context->ws_authenticated = false;
        context->ws_subscribed = false;
    }
}

bool ha_ws_context_active(HaStateSyncContext *context)
{
    if (context == nullptr) {
        return false;
    }
    SemaphoreLockGuard guard(context->lock);
    if (!guard.take(1000)) {
        return false;
    }
    return context->ws_connected && context->ws_authenticated && context->ws_subscribed && !context->ws_failed;
}

bool ha_ws_context_take_initial_sync_request(HaStateSyncContext *context)
{
    if (context == nullptr) {
        return false;
    }
    SemaphoreLockGuard guard(context->lock);
    if (!guard.take(1000)) {
        return false;
    }
    const bool requested = context->initial_sync_requested;
    context->initial_sync_requested = false;
    return requested;
}

void ha_ws_context_mark_parse_error(HaStateSyncContext *context)
{
    if (context == nullptr) {
        return;
    }
    SemaphoreLockGuard guard(context->lock);
    if (!guard.take(1000)) {
        return;
    }
    ++context->ws_parse_errors;
    ha_runtime_record_parse_error();
}

void ha_ws_send_text(esp_websocket_client_handle_t client,
                     HaStateSyncContext *context,
                     const std::string &message,
                     const char *description)
{
    if (client == nullptr) {
        return;
    }
    const int sent = esp_websocket_client_send_text(client,
                                                    message.c_str(),
                                                    static_cast<int>(message.size()),
                                                    pdMS_TO_TICKS(1000));
    if (sent < 0) {
        ESP_LOGW(kTag, "HA WebSocket failed to send %s", description);
        if (context != nullptr) {
            SemaphoreLockGuard guard(context->lock);
            if (guard.take(1000)) {
                context->ws_failed = true;
            }
        }
        ha_runtime_mark_error();
    }
}

void ha_ws_process_message(HaStateSyncContext *context,
                           esp_websocket_client_handle_t client,
                           std::string_view message_json)
{
    if (context == nullptr) {
        return;
    }

    zigbee_mirror::HaWsMessage message;
    std::string error;
    if (!zigbee_mirror::parse_ha_ws_message(message_json, &message, &error)) {
        ha_ws_context_mark_parse_error(context);
        ESP_LOGW(kTag, "HA WebSocket message parse failed: %s", error.c_str());
        return;
    }

    {
        SemaphoreLockGuard guard(context->lock);
        if (guard.take(1000)) {
            context->last_ws_message_us = esp_timer_get_time();
        }
    }
    ha_runtime_record_ws_message();

    switch (message.type) {
    case zigbee_mirror::HaWsMessageType::AuthRequired: {
        const std::string auth = zigbee_mirror::ha_auth_message(context->config.home_assistant.token);
        ha_ws_send_text(client, context, auth, "auth");
        break;
    }
    case zigbee_mirror::HaWsMessageType::AuthOk: {
        SemaphoreLockGuard guard(context->lock);
        if (guard.take(1000)) {
            context->ws_authenticated = true;
            context->ws_failed = false;
        }
        ha_runtime_set_ws_authenticated(true);
        const std::string subscribe = zigbee_mirror::ha_subscribe_state_changed_message(kHaWsSubscribeStateChangedId);
        ha_ws_send_text(client, context, subscribe, "state_changed subscription");
        break;
    }
    case zigbee_mirror::HaWsMessageType::AuthInvalid: {
        SemaphoreLockGuard guard(context->lock);
        if (guard.take(1000)) {
            context->ws_failed = true;
        }
        ha_runtime_set_ws_authenticated(false);
        ESP_LOGW(kTag,
                 "HA WebSocket authentication failed: %s",
                 message.message.empty() ? "(no message)" : message.message.c_str());
        break;
    }
    case zigbee_mirror::HaWsMessageType::Result:
        if (message.id == kHaWsSubscribeStateChangedId) {
            SemaphoreLockGuard guard(context->lock);
            if (guard.take(1000)) {
                context->ws_subscribed = message.success;
                context->ws_failed = !message.success;
                context->initial_sync_requested = message.success;
            }
            ha_runtime_set_ws_subscribed(message.success);
            if (message.success) {
                ESP_LOGI(kTag, "HA WebSocket state_changed subscription active");
            } else {
                ESP_LOGW(kTag,
                         "HA WebSocket state_changed subscription failed: %s",
                         message.message.empty() ? "(no message)" : message.message.c_str());
            }
        }
        break;
    case zigbee_mirror::HaWsMessageType::StateChanged: {
        if (message.event_type != "state_changed" || !message.has_state) {
            break;
        }
        {
            SemaphoreLockGuard guard(context->lock);
            if (guard.take(1000)) {
                ++context->ws_events;
                context->last_ws_event_us = esp_timer_get_time();
            }
        }
        const bool report_sent = sync_ha_state_to_h2(context, message.state, "HA WebSocket");
        ha_runtime_record_ws_event(report_sent);
        if (report_sent) {
            SemaphoreLockGuard guard(context->lock);
            if (guard.take(1000)) {
                ++context->ws_reports;
            }
        }
        break;
    }
    case zigbee_mirror::HaWsMessageType::Unknown:
        break;
    }
}

void ha_ws_event_handler(void *handler_args,
                         esp_event_base_t base,
                         int32_t event_id,
                         void *event_data)
{
    (void)base;
    auto *context = static_cast<HaStateSyncContext *>(handler_args);
    auto *data = static_cast<esp_websocket_event_data_t *>(event_data);

    switch (event_id) {
    case WEBSOCKET_EVENT_CONNECTED:
        ha_ws_context_set_connected(context, true);
        ha_runtime_set_ws_connected(true);
        ESP_LOGI(kTag, "HA WebSocket connected");
        break;
    case WEBSOCKET_EVENT_DISCONNECTED:
        ha_ws_context_set_connected(context, false);
        ha_runtime_set_ws_connected(false);
        ESP_LOGW(kTag, "HA WebSocket disconnected");
        break;
    case WEBSOCKET_EVENT_CLOSED:
        ha_ws_context_set_connected(context, false);
        ha_runtime_set_ws_connected(false);
        ESP_LOGW(kTag, "HA WebSocket closed");
        break;
    case WEBSOCKET_EVENT_ERROR:
        if (context != nullptr) {
            SemaphoreLockGuard guard(context->lock);
            if (guard.take(1000)) {
                context->ws_failed = true;
            }
        }
        ha_runtime_mark_error();
        if (data != nullptr && data->error_handle.esp_transport_sock_errno != 0) {
            ESP_LOGW(kTag,
                     "HA WebSocket error: errno=%d tls=%s stack=%d flags=%d handshake=%d",
                     data->error_handle.esp_transport_sock_errno,
                     esp_err_to_name(data->error_handle.esp_tls_last_esp_err),
                     data->error_handle.esp_tls_stack_err,
                     data->error_handle.esp_tls_cert_verify_flags,
                     data->error_handle.esp_ws_handshake_status_code);
        } else {
            ESP_LOGW(kTag, "HA WebSocket error");
        }
        break;
    case WEBSOCKET_EVENT_DATA:
        if (context == nullptr || data == nullptr || data->data_ptr == nullptr || data->data_len <= 0) {
            break;
        }
        if (data->op_code != 0x1 && data->op_code != 0x0) {
            break;
        }
        if (data->payload_offset == 0) {
            context->ws_rx_buffer.clear();
        }
        if (context->ws_rx_buffer.size() + static_cast<size_t>(data->data_len) > kHaWebSocketMaxMessageBytes) {
            context->ws_rx_buffer.clear();
            ha_ws_context_mark_parse_error(context);
            ESP_LOGW(kTag, "HA WebSocket message is too large");
            break;
        }
        context->ws_rx_buffer.append(data->data_ptr, static_cast<size_t>(data->data_len));
        if (data->fin || data->payload_offset + data->data_len >= data->payload_len) {
            const std::string complete_message = std::move(context->ws_rx_buffer);
            context->ws_rx_buffer.clear();
            ha_ws_process_message(context, data->client, complete_message);
        }
        break;
    default:
        break;
    }
}

bool bridge_config_identity_matches(const zigbee_mirror::BridgeConfig &a,
                                    const zigbee_mirror::BridgeConfig &b)
{
    if (a.home_assistant.url != b.home_assistant.url ||
        a.home_assistant.connect_address != b.home_assistant.connect_address ||
        a.home_assistant.token != b.home_assistant.token ||
        a.home_assistant.tls_mode != b.home_assistant.tls_mode ||
        a.home_assistant.websocket_tls_mode != b.home_assistant.websocket_tls_mode ||
        a.home_assistant.ca_cert_pem != b.home_assistant.ca_cert_pem ||
        a.home_assistant.skip_cert_common_name_check != b.home_assistant.skip_cert_common_name_check ||
        a.mappings.size() != b.mappings.size()) {
        return false;
    }

    for (size_t i = 0; i < a.mappings.size(); ++i) {
        const zigbee_mirror::Mapping &left = a.mappings[i];
        const zigbee_mirror::Mapping &right = b.mappings[i];
        if (left.endpoint_id != right.endpoint_id ||
            left.domain != right.domain ||
            left.sensor_kind != right.sensor_kind ||
            left.name != right.name ||
            left.entity_id != right.entity_id) {
            return false;
        }
    }
    return true;
}

std::string effective_ha_websocket_tls_mode(const zigbee_mirror::BridgeConfig &config)
{
    const std::string ws_tls_mode = config.home_assistant.websocket_tls_mode.empty()
                                        ? "inherit"
                                        : config.home_assistant.websocket_tls_mode;
    if (ws_tls_mode == "inherit") {
        return config.home_assistant.tls_mode.empty() ? "system" : config.home_assistant.tls_mode;
    }
    return ws_tls_mode;
}

esp_websocket_client_handle_t start_ha_websocket_client(HaStateSyncContext *context,
                                                        std::string *uri_storage,
                                                        std::string *headers_storage,
                                                        std::string *cert_common_name_storage)
{
    if (context == nullptr ||
        uri_storage == nullptr ||
        headers_storage == nullptr ||
        cert_common_name_storage == nullptr) {
        return nullptr;
    }
    if (!ha_config_ready(context->config) || context->config.mappings.empty()) {
        return nullptr;
    }

    const HaRequestTarget target = ha_request_target(context->config, "/api/websocket");
    if (!target.valid) {
        ESP_LOGW(kTag, "HA WebSocket target invalid: %s", target.error.c_str());
        return nullptr;
    }

    *uri_storage = http_url_to_websocket_url(target.url);
    if (uri_storage->empty()) {
        ESP_LOGW(kTag, "HA WebSocket URL must start with http:// or https://");
        return nullptr;
    }

    headers_storage->clear();
    cert_common_name_storage->clear();
    // The ESP WebSocket transport always emits its own Host header from the
    // connection target. Adding another Host header makes Home Assistant/aiohttp
    // reject the handshake with HTTP 400 before Sec-WebSocket-Accept is sent.

    esp_websocket_client_config_t ws_config = {};
    ws_config.uri = uri_storage->c_str();
    ws_config.user_context = context;
    ws_config.task_name = "ha_ws";
    ws_config.task_stack = kHaWebSocketClientTaskStackSize;
    ws_config.task_prio = tskIDLE_PRIORITY + 1;
    ws_config.buffer_size = 4096;
    ws_config.host_header = target.host_header.empty() ? nullptr : target.host_header.c_str();
    ws_config.headers = headers_storage->empty() ? nullptr : headers_storage->c_str();
    ws_config.reconnect_timeout_ms = kHaWebSocketReconnectTimeoutMs;
    ws_config.network_timeout_ms = kHaWebSocketNetworkTimeoutMs;
    ws_config.ping_interval_sec = kHaWebSocketPingIntervalSeconds;
    ws_config.keep_alive_enable = true;

    const bool wss = is_wss_url(*uri_storage);
    const std::string effective_ws_tls_mode = wss ? effective_ha_websocket_tls_mode(context->config) : "plain";
    if (wss) {
        const std::string &tls_mode = effective_ws_tls_mode;
        if (tls_mode == "custom_ca") {
            if (context->config.home_assistant.ca_cert_pem.empty()) {
                ESP_LOGW(kTag, "HA WebSocket custom CA certificate is not configured");
                return nullptr;
            }
            ws_config.cert_pem = context->config.home_assistant.ca_cert_pem.c_str();
            ws_config.skip_cert_common_name_check = context->config.home_assistant.skip_cert_common_name_check;
        } else if (tls_mode == "insecure") {
            ws_config.skip_cert_common_name_check = true;
        } else {
            ws_config.crt_bundle_attach = esp_crt_bundle_attach;
            ws_config.skip_cert_common_name_check = context->config.home_assistant.skip_cert_common_name_check;
        }
        if (!target.tls_common_name.empty() && !ws_config.skip_cert_common_name_check) {
            *cert_common_name_storage = target.tls_common_name;
            ws_config.cert_common_name = cert_common_name_storage->c_str();
        }
    }

    ESP_LOGI(kTag,
             "HA WebSocket connecting: url=%s connect=%s:%d connectAddress=%s originalHost=%s wsHostHeader=%s tlsCommonName=%s tlsMode=%s configuredWsTlsMode=%s",
             uri_storage->c_str(),
             target.connect_host.empty() ? "(unknown)" : target.connect_host.c_str(),
             target.connect_port,
             target.uses_connect_address ? "yes" : "no",
             target.host_header.empty() ? "(default)" : target.host_header.c_str(),
             target.host_header.empty() ? "auto" : target.host_header.c_str(),
             target.tls_common_name.empty() ? "(default)" : target.tls_common_name.c_str(),
             effective_ws_tls_mode.c_str(),
             context->config.home_assistant.websocket_tls_mode.empty()
                 ? "inherit"
                 : context->config.home_assistant.websocket_tls_mode.c_str());

    esp_websocket_client_handle_t client = esp_websocket_client_init(&ws_config);
    if (client == nullptr) {
        ESP_LOGW(kTag, "failed to initialize HA WebSocket client");
        return nullptr;
    }

    esp_err_t err = esp_websocket_register_events(client, WEBSOCKET_EVENT_ANY, ha_ws_event_handler, context);
    if (err != ESP_OK) {
        ESP_LOGW(kTag, "failed to register HA WebSocket events: %s", esp_err_to_name(err));
        esp_websocket_client_destroy(client);
        return nullptr;
    }

    err = esp_websocket_client_start(client);
    if (err != ESP_OK) {
        ESP_LOGW(kTag, "failed to start HA WebSocket client: %s", esp_err_to_name(err));
        esp_websocket_client_destroy(client);
        return nullptr;
    }
    return client;
}

void stop_ha_websocket_client(esp_websocket_client_handle_t client)
{
    if (client == nullptr) {
        return;
    }
    esp_websocket_client_stop(client);
    esp_websocket_client_destroy(client);
}

void ha_state_monitor_task(void *arg)
{
    (void)arg;

    vTaskDelay(pdMS_TO_TICKS(5000));
    while (true) {
        HaStateSyncContext context;
        context.lock = xSemaphoreCreateMutex();
        if (context.lock == nullptr) {
            ESP_LOGE(kTag, "failed to create HA state sync mutex");
            vTaskDelay(pdMS_TO_TICKS(5000));
            continue;
        }
        context.cache.reserve(8);

        context.config = read_bridge_config();
        std::string error;
        if (!ha_config_ready(context.config) ||
            context.config.mappings.empty() ||
            !context.registry.set_mappings(context.config.mappings, &error)) {
            if (!error.empty()) {
                ESP_LOGW(kTag, "HA state monitor skipped invalid mappings: %s", error.c_str());
            }
            ha_runtime_set_state(ha_config_ready(context.config)
                                     ? HaRuntimeState::Configured
                                     : HaRuntimeState::NotConfigured);
            vSemaphoreDelete(context.lock);
            vTaskDelay(pdMS_TO_TICKS(5000));
            continue;
        }
        ha_runtime_set_state(HaRuntimeState::WaitingNetwork);
        if (!wait_for_ethernet_ipv4_ready("HA state monitor", kHaStateNetworkReadyWaitMs)) {
            vSemaphoreDelete(context.lock);
            vTaskDelay(pdMS_TO_TICKS(2000));
            continue;
        }
        ha_runtime_set_state(HaRuntimeState::Connecting);

        std::string ws_uri;
        std::string ws_headers;
        std::string ws_cert_common_name;
        esp_websocket_client_handle_t client = start_ha_websocket_client(&context,
                                                                         &ws_uri,
                                                                         &ws_headers,
                                                                         &ws_cert_common_name);
        if (client == nullptr) {
            ha_runtime_mark_error();
            if (ethernet_ipv4_ready()) {
                poll_ha_state_once(&context, "HA fallback poll");
            } else {
                ESP_LOGI(kTag, "HA fallback poll skipped: Ethernet IPv4 is not ready");
            }
            vSemaphoreDelete(context.lock);
            vTaskDelay(pdMS_TO_TICKS(10000));
            continue;
        }
        int64_t next_fallback_poll_us = esp_timer_get_time() + 5000000LL;

        while (true) {
            const zigbee_mirror::BridgeConfig latest_config = read_bridge_config();
            if (!bridge_config_identity_matches(context.config, latest_config) ||
                !ethernet_ipv4_ready() ||
                !ha_config_ready(latest_config)) {
                break;
            }

            if (ha_ws_context_take_initial_sync_request(&context)) {
                poll_ha_state_once(&context, "HA WebSocket initial sync");
            }

            const int64_t now = esp_timer_get_time();
            if (!ha_ws_context_active(&context) && now >= next_fallback_poll_us) {
                poll_ha_state_once(&context, "HA fallback poll");
                next_fallback_poll_us = now + static_cast<int64_t>(ZM_HA_STATE_FALLBACK_POLL_INTERVAL_MS) * 1000LL;
            }

            vTaskDelay(pdMS_TO_TICKS(1000));
        }

        stop_ha_websocket_client(client);
        vSemaphoreDelete(context.lock);
        vTaskDelay(pdMS_TO_TICKS(2000));
    }
}

void start_ha_state_monitor()
{
    if (g_ha_state_monitor_task != nullptr) {
        return;
    }

    if (xTaskCreate(ha_state_monitor_task,
                    "ha_state_mon",
                    kHaStateMonitorTaskStackSize,
                    nullptr,
                    tskIDLE_PRIORITY + 1,
                    &g_ha_state_monitor_task) != pdPASS) {
        ESP_LOGE(kTag, "failed to start HA state monitor task");
        return;
    }

    ESP_LOGI(kTag, "HA state monitor task started");
}

esp_err_t h2_uart_query_info(uint16_t sequence, uint32_t timeout_ms, H2RuntimeInfo *out)
{
    if (!g_h2_uart.installed) {
        return ESP_ERR_INVALID_STATE;
    }

    const std::vector<uint8_t> request_payload = zigbee_mirror::ota_protocol::make_info_request_payload();
    const std::vector<uint8_t> request_frame = h2_uart_make_control_frame(sequence, request_payload);
    if (out != nullptr) {
        out->query = {};
        out->query.sequence = sequence;
        out->query.baud = static_cast<uint32_t>(g_h2_uart.active_baud);
        out->query.tx_bytes = static_cast<uint32_t>(request_frame.size());
        out->query.tx_hex = bytes_to_hex(request_frame.data(), request_frame.size());
    }

    ESP_LOGI(kTag,
             "H2 UART info query: seq=%u baud=%d tx_gpio=%d rx_gpio=%d request=%u bytes hex=%s",
             sequence,
             g_h2_uart.active_baud,
             ZM_H2_UART_TX_GPIO,
             ZM_H2_UART_RX_GPIO,
             static_cast<unsigned>(request_frame.size()),
             bytes_to_hex(request_frame.data(), request_frame.size()).c_str());

    esp_err_t err = h2_uart_write_frame_bytes(request_frame);
    if (err != ESP_OK) {
        return err;
    }

    zigbee_mirror::FrameDecoder decoder;
    zigbee_mirror::Frame frame;
    uint8_t buffer[128] = {};
    const TickType_t timeout_ticks = pdMS_TO_TICKS(timeout_ms);
    const TickType_t start_ticks = xTaskGetTickCount();

    while ((xTaskGetTickCount() - start_ticks) < timeout_ticks) {
        const TickType_t elapsed_ticks = xTaskGetTickCount() - start_ticks;
        const TickType_t remaining_ticks = timeout_ticks > elapsed_ticks ? timeout_ticks - elapsed_ticks : 0;
        const TickType_t wait_ticks = std::min<TickType_t>(pdMS_TO_TICKS(100), remaining_ticks);
        const int read = uart_read_bytes(h2_uart_port(), buffer, sizeof(buffer), wait_ticks);
        if (read < 0) {
            return ESP_FAIL;
        }
        if (read == 0) {
            continue;
        }
        if (out != nullptr) {
            if (out->query.rx_reads == 0) {
                out->query.rx_first_read_hex = bytes_to_hex(buffer, static_cast<size_t>(read));
                out->query.rx_matches_tx_prefix =
                    static_cast<size_t>(read) <= request_frame.size() &&
                    std::memcmp(buffer, request_frame.data(), static_cast<size_t>(read)) == 0;
            }
            out->query.rx_reads++;
            out->query.rx_bytes += static_cast<uint32_t>(read);
        }
        ESP_LOGI(kTag,
                 "H2 UART RX while waiting for seq=%u: %d bytes hex=%s",
                 sequence,
                 read,
                 bytes_to_hex(buffer, static_cast<size_t>(read)).c_str());

        for (int i = 0; i < read; ++i) {
            const zigbee_mirror::DecodeStatus status = decoder.push(buffer[i], &frame);
            if (status == zigbee_mirror::DecodeStatus::CrcError) {
                if (out != nullptr) {
                    out->query.crc_errors++;
                }
                ESP_LOGW(kTag, "H2 UART frame CRC error while waiting for seq=%u", sequence);
                continue;
            }
            if (status == zigbee_mirror::DecodeStatus::ProtocolError) {
                if (out != nullptr) {
                    out->query.protocol_errors++;
                }
                ESP_LOGW(kTag, "H2 UART frame protocol error while waiting for seq=%u", sequence);
                continue;
            }
            if (status != zigbee_mirror::DecodeStatus::FrameReady) {
                continue;
            }

            if (out != nullptr) {
                out->query.frames++;
                out->query.last_frame_type = static_cast<uint32_t>(frame.type);
                out->query.last_frame_payload_bytes = static_cast<uint32_t>(frame.payload.size());
            }
            if (h2_uart_handle_async_frame(frame)) {
                continue;
            }
            if (frame.sequence != sequence) {
                if (out != nullptr) {
                    out->query.ignored_frames++;
                }
                ESP_LOGW(kTag,
                         "H2 UART ignored frame: wanted seq=%u got seq=%u type=%u payload=%u bytes",
                         sequence,
                         frame.sequence,
                         static_cast<unsigned>(frame.type),
                         static_cast<unsigned>(frame.payload.size()));
                continue;
            }

            if (out != nullptr) {
                out->query.matching_frames++;
            }

            if (frame.type == zigbee_mirror::FrameType::Status) {
                zigbee_mirror::ota_protocol::InfoPayload info;
                if (!zigbee_mirror::ota_protocol::parse_info_response_payload(frame.payload, &info)) {
                    if (out != nullptr) {
                        out->query.parse_errors++;
                    }
                    ESP_LOGW(kTag,
                             "H2 UART info response parse failed: seq=%u payload=%u bytes",
                             sequence,
                             static_cast<unsigned>(frame.payload.size()));
                    continue;
                }

                if (out != nullptr) {
                    out->reachable = true;
                    out->info = std::move(info);
                    out->message = "online";
                }
                return ESP_OK;
            }

            if (frame.type == zigbee_mirror::FrameType::Error) {
                zigbee_mirror::ota_protocol::AckPayload ack;
                if (zigbee_mirror::ota_protocol::parse_ack_payload(frame.payload, &ack) &&
                    ack.command == zigbee_mirror::ota_protocol::kCommandInfo) {
                    if (out != nullptr) {
                        out->message = ack.message;
                    }
                    return ESP_ERR_INVALID_RESPONSE;
                }
            }

            if (out != nullptr) {
                out->query.unexpected_frames++;
                out->query.last_unexpected_frame_type = static_cast<uint32_t>(frame.type);
                out->query.last_unexpected_payload_bytes = static_cast<uint32_t>(frame.payload.size());
            }
            ESP_LOGW(kTag,
                     "H2 UART unexpected frame type: seq=%u type=%u payload=%u bytes",
                     sequence,
                     static_cast<unsigned>(frame.type),
                     static_cast<unsigned>(frame.payload.size()));
        }
    }

    if (out != nullptr) {
        ESP_LOGW(kTag,
                 "H2 UART info query timed out: seq=%u tx=%lu rx=%lu reads=%lu frames=%lu crc=%lu protocol=%lu parse=%lu ignored=%lu",
                 sequence,
                 static_cast<unsigned long>(out->query.tx_bytes),
                 static_cast<unsigned long>(out->query.rx_bytes),
                 static_cast<unsigned long>(out->query.rx_reads),
                 static_cast<unsigned long>(out->query.frames),
                 static_cast<unsigned long>(out->query.crc_errors),
                 static_cast<unsigned long>(out->query.protocol_errors),
                 static_cast<unsigned long>(out->query.parse_errors),
                 static_cast<unsigned long>(out->query.ignored_frames));
    }
    return ESP_ERR_TIMEOUT;
}

esp_err_t h2_uart_autotune_query_info(uint16_t sequence, uint32_t timeout_ms, H2RuntimeInfo *out)
{
    const int original_baud = g_h2_uart.active_baud;
    int tried[sizeof(kH2UartBaudCandidates) / sizeof(kH2UartBaudCandidates[0]) + 1] = {};
    size_t tried_count = 0;

    auto try_baud = [&](int baud, H2RuntimeInfo *status) -> esp_err_t {
        if (baud <= 0) {
            return ESP_ERR_INVALID_ARG;
        }
        for (size_t i = 0; i < tried_count; ++i) {
            if (tried[i] == baud) {
                return ESP_ERR_NOT_FOUND;
            }
        }
        tried[tried_count++] = baud;

        esp_err_t err = h2_uart_set_baud_rate(baud);
        if (err != ESP_OK) {
            return err;
        }

        uart_flush_input(h2_uart_port());
        err = h2_uart_query_info(sequence, timeout_ms, status);
        if (err == ESP_OK) {
            ESP_LOGI(kTag, "H2 UART auto-tune selected baud=%d", baud);
        } else {
            ESP_LOGW(kTag, "H2 UART auto-tune probe failed: baud=%d err=%s", baud, esp_err_to_name(err));
        }
        return err;
    };

    H2RuntimeInfo attempt;
    esp_err_t last_err = try_baud(g_h2_uart.active_baud, &attempt);
    if (last_err == ESP_OK) {
        if (out != nullptr) {
            *out = std::move(attempt);
        }
        return ESP_OK;
    }
    if (out != nullptr) {
        *out = attempt;
    }

    for (int baud : kH2UartBaudCandidates) {
        attempt = {};
        const esp_err_t err = try_baud(baud, &attempt);
        if (err == ESP_ERR_NOT_FOUND) {
            continue;
        }
        last_err = err;
        if (err == ESP_OK) {
            if (out != nullptr) {
                *out = std::move(attempt);
            }
            return ESP_OK;
        }
        if (out != nullptr) {
            *out = attempt;
        }
    }

    if (g_h2_uart.active_baud != original_baud) {
        h2_uart_set_baud_rate(original_baud);
    }
    return last_err;
}

esp_err_t h2_uart_wait_ota_ack(uint16_t sequence, uint8_t expected_command, uint32_t timeout_ms, H2OtaAck *out)
{
    if (!g_h2_uart.installed) {
        return ESP_ERR_INVALID_STATE;
    }

    zigbee_mirror::FrameDecoder decoder;
    zigbee_mirror::Frame frame;
    uint8_t buffer[128] = {};
    const TickType_t timeout_ticks = pdMS_TO_TICKS(timeout_ms);
    const TickType_t start_ticks = xTaskGetTickCount();

    while ((xTaskGetTickCount() - start_ticks) < timeout_ticks) {
        const TickType_t elapsed_ticks = xTaskGetTickCount() - start_ticks;
        const TickType_t remaining_ticks = timeout_ticks > elapsed_ticks ? timeout_ticks - elapsed_ticks : 0;
        const TickType_t wait_ticks = std::min<TickType_t>(pdMS_TO_TICKS(100), remaining_ticks);
        const int read = uart_read_bytes(h2_uart_port(), buffer, sizeof(buffer), wait_ticks);
        if (read < 0) {
            return ESP_FAIL;
        }
        if (read == 0) {
            continue;
        }

        for (int i = 0; i < read; ++i) {
            const zigbee_mirror::DecodeStatus status = decoder.push(buffer[i], &frame);
            if (status != zigbee_mirror::DecodeStatus::FrameReady) {
                continue;
            }

            if (h2_uart_handle_async_frame(frame)) {
                continue;
            }

            if (frame.sequence != sequence ||
                (frame.type != zigbee_mirror::FrameType::Status &&
                 frame.type != zigbee_mirror::FrameType::Error)) {
                continue;
            }

            zigbee_mirror::ota_protocol::AckPayload ack;
            if (!zigbee_mirror::ota_protocol::parse_ack_payload(frame.payload, &ack) ||
                ack.command != expected_command) {
                continue;
            }

            if (out != nullptr) {
                out->received = true;
                out->command = ack.command;
                out->result = ack.result;
                out->offset = ack.offset;
                out->message = ack.message;
            }

            if (ack.result == zigbee_mirror::ota_protocol::kResultOk) {
                return ESP_OK;
            }

            ESP_LOGW(kTag,
                     "H2 OTA command %s rejected at offset %lu: %s",
                     zigbee_mirror::ota_protocol::command_name(ack.command),
                     static_cast<unsigned long>(ack.offset),
                     ack.message.c_str());
            return ESP_ERR_INVALID_RESPONSE;
        }
    }

    return ESP_ERR_TIMEOUT;
}

esp_err_t h2_uart_wait_status(uint16_t sequence,
                              zigbee_mirror::StatusCode expected_code,
                              uint32_t timeout_ms,
                              H2StatusAck *out)
{
    if (!g_h2_uart.installed) {
        return ESP_ERR_INVALID_STATE;
    }

    zigbee_mirror::FrameDecoder decoder;
    zigbee_mirror::Frame frame;
    uint8_t buffer[256] = {};
    const TickType_t timeout_ticks = pdMS_TO_TICKS(timeout_ms);
    const TickType_t start_ticks = xTaskGetTickCount();

    while ((xTaskGetTickCount() - start_ticks) < timeout_ticks) {
        const TickType_t elapsed_ticks = xTaskGetTickCount() - start_ticks;
        const TickType_t remaining_ticks = timeout_ticks > elapsed_ticks ? timeout_ticks - elapsed_ticks : 0;
        const TickType_t wait_ticks = std::min<TickType_t>(pdMS_TO_TICKS(100), remaining_ticks);
        const int read = uart_read_bytes(h2_uart_port(), buffer, sizeof(buffer), wait_ticks);
        if (read < 0) {
            return ESP_FAIL;
        }
        if (read == 0) {
            continue;
        }

        for (int i = 0; i < read; ++i) {
            const zigbee_mirror::DecodeStatus status = decoder.push(buffer[i], &frame);
            if (status != zigbee_mirror::DecodeStatus::FrameReady) {
                continue;
            }

            if (h2_uart_handle_async_frame(frame)) {
                continue;
            }

            if (frame.sequence != sequence ||
                (frame.type != zigbee_mirror::FrameType::Status &&
                 frame.type != zigbee_mirror::FrameType::Error)) {
                continue;
            }

            zigbee_mirror::StatusPayload status_payload;
            if (!zigbee_mirror::parse_status_payload(frame.payload, &status_payload)) {
                continue;
            }

            if (out != nullptr) {
                out->received = true;
                out->code = status_payload.code;
                out->message = status_payload.message;
            }

            if (frame.type == zigbee_mirror::FrameType::Status &&
                status_payload.code == expected_code) {
                return ESP_OK;
            }

            ESP_LOGW(kTag,
                     "H2 status rejected: seq=%u code=%u message=%s",
                     sequence,
                     static_cast<unsigned>(status_payload.code),
                     status_payload.message.c_str());
            return ESP_ERR_INVALID_RESPONSE;
        }
    }

    return ESP_ERR_TIMEOUT;
}

esp_err_t h2_uart_send_ota_command(uint16_t sequence,
                                   uint8_t expected_command,
                                   const std::vector<uint8_t> &payload,
                                   uint32_t timeout_ms,
                                   H2OtaAck *ack)
{
    esp_err_t err = h2_uart_write_control_frame(sequence, payload);
    if (err != ESP_OK) {
        return err;
    }

    return h2_uart_wait_ota_ack(sequence, expected_command, timeout_ms, ack);
}

void h2_uart_send_ota_abort(uint16_t sequence)
{
    if (!g_h2_uart.installed) {
        return;
    }

    H2OtaAck ack;
    const esp_err_t err = h2_uart_send_ota_command(sequence,
                                                  zigbee_mirror::ota_protocol::kCommandAbort,
                                                  zigbee_mirror::ota_protocol::make_abort_payload(),
                                                  1000,
                                                  &ack);
    if (err != ESP_OK) {
        ESP_LOGW(kTag, "H2 OTA abort command was not acknowledged: %s", esp_err_to_name(err));
    }
}

esp_err_t h2_uart_send_zigbee_pair(uint16_t sequence,
                                   uint16_t pairing_window_s,
                                   uint32_t ack_timeout_ms,
                                   H2OtaAck *ack)
{
    return h2_uart_send_ota_command(sequence,
                                    zigbee_mirror::ota_protocol::kCommandZigbeePair,
                                    zigbee_mirror::ota_protocol::make_zigbee_pair_payload(pairing_window_s),
                                    ack_timeout_ms,
                                    ack);
}

esp_err_t h2_uart_send_restart(uint16_t sequence, uint32_t ack_timeout_ms, H2OtaAck *ack)
{
    return h2_uart_send_ota_command(sequence,
                                    zigbee_mirror::ota_protocol::kCommandRestart,
                                    zigbee_mirror::ota_protocol::make_restart_payload(),
                                    ack_timeout_ms,
                                    ack);
}

esp_err_t h2_uart_send_zigbee_scan(uint16_t sequence,
                                   uint32_t channel_mask,
                                   uint8_t scan_duration,
                                   uint32_t ack_timeout_ms,
                                   H2OtaAck *ack)
{
    return h2_uart_send_ota_command(sequence,
                                    zigbee_mirror::ota_protocol::kCommandZigbeeScan,
                                    zigbee_mirror::ota_protocol::make_zigbee_scan_payload(channel_mask, scan_duration),
                                    ack_timeout_ms,
                                    ack);
}

esp_err_t h2_uart_send_zigbee_leave(uint16_t sequence, uint32_t ack_timeout_ms, H2OtaAck *ack)
{
    return h2_uart_send_ota_command(sequence,
                                    zigbee_mirror::ota_protocol::kCommandZigbeeLeave,
                                    zigbee_mirror::ota_protocol::make_zigbee_leave_payload(),
                                    ack_timeout_ms,
                                    ack);
}

esp_err_t h2_uart_send_zigbee_rejoin(uint16_t sequence,
                                     uint16_t pairing_window_s,
                                     uint32_t ack_timeout_ms,
                                     H2OtaAck *ack)
{
    return h2_uart_send_ota_command(sequence,
                                    zigbee_mirror::ota_protocol::kCommandZigbeeRejoin,
                                    zigbee_mirror::ota_protocol::make_zigbee_rejoin_payload(pairing_window_s),
                                    ack_timeout_ms,
                                    ack);
}

std::string h2_ota_failure_message(const char *phase, esp_err_t err, const H2OtaAck &ack)
{
    std::string message = phase != nullptr ? phase : "H2 OTA";
    message += " failed";
    if (ack.received && !ack.message.empty()) {
        message += ": ";
        message += ack.message;
    } else {
        message += ": ";
        message += esp_err_to_name(err);
    }
    return message;
}

bool h2_uart_query_saw_local_echo(const H2UartQueryDiagnostics &query);

H2EndpointSyncResult h2_uart_sync_endpoint_config(const std::vector<zigbee_mirror::Mapping> &mappings)
{
    H2EndpointSyncResult result;
    result.mapping_count = static_cast<uint32_t>(mappings.size());

    const std::string transport = read_h2_link_transport();
    if (transport != kH2LinkTransportUartGpio) {
        result.skipped = true;
        result.message = "H2 endpoint sync requires uart_gpio transport";
        return result;
    }

    if (!g_h2_uart.installed) {
        result.skipped = true;
        result.err = ESP_ERR_INVALID_STATE;
        result.message = "H2 UART runtime is not active";
        return result;
    }

    H2UartLockGuard lock;
    if (!lock.take(1000)) {
        result.err = ESP_ERR_TIMEOUT;
        result.message = "H2 UART is busy";
        return result;
    }

    uart_flush_input(h2_uart_port());

    auto next_endpoint_sync_sequence = []() {
        static uint16_t endpoint_config_sequence = 3000;
        const uint16_t sequence = endpoint_config_sequence++;
        if (endpoint_config_sequence < 3000) {
            endpoint_config_sequence = 3000;
        }
        return sequence;
    };

    const uint16_t probe_sequence = next_endpoint_sync_sequence();
    const uint16_t config_sequence = next_endpoint_sync_sequence();
    result.sequence = config_sequence;

    H2RuntimeInfo status;
    esp_err_t err = h2_uart_autotune_query_info(probe_sequence,
                                                ZM_H2_UART_AUTOTUNE_PROBE_TIMEOUT_MS,
                                                &status);
    if (err != ESP_OK) {
        result.attempted = true;
        result.err = err;
        result.message = status.message.empty() ? "H2 did not respond before endpoint sync" : status.message;
        if (err == ESP_ERR_TIMEOUT && h2_uart_query_saw_local_echo(status.query)) {
            result.message = "P4 UART RX received its own endpoint sync probe; check H2 TX wiring";
        }
        return result;
    }

    const uint16_t sequence = config_sequence;
    const std::vector<uint8_t> payload = zigbee_mirror::make_endpoint_config_payload(mappings);
    const std::vector<uint8_t> frame = zigbee_mirror::encode_frame({
        zigbee_mirror::FrameType::EndpointConfig,
        sequence,
        payload,
    });

    ESP_LOGI(kTag,
             "H2 endpoint config sync: seq=%u mappings=%u payload=%u frame=%u baud=%d",
             sequence,
             static_cast<unsigned>(mappings.size()),
             static_cast<unsigned>(payload.size()),
             static_cast<unsigned>(frame.size()),
             g_h2_uart.active_baud);

    result.attempted = true;
    clear_h2_reported_endpoint_states();
    err = h2_uart_write_frame_bytes(frame);
    if (err != ESP_OK) {
        result.err = err;
        result.message = std::string("H2 endpoint config write failed: ") + esp_err_to_name(err);
        return result;
    }

    H2StatusAck ack;
    err = h2_uart_wait_status(sequence,
                              zigbee_mirror::StatusCode::EndpointConfigApplied,
                              ZM_H2_ENDPOINT_CONFIG_TIMEOUT_MS,
                              &ack);
    result.err = err;
    if (ack.received) {
        result.status_code = ack.code;
        result.message = ack.message;
    }

    if (err != ESP_OK) {
        if (result.message.empty()) {
            result.message = std::string("H2 endpoint config was not acknowledged: ") + esp_err_to_name(err);
        }
        return result;
    }

    result.ok = true;
    if (result.message.empty()) {
        result.message = "endpoint config synced";
    }

    H2RuntimeInfo refreshed;
    err = h2_uart_query_info(next_endpoint_sync_sequence(),
                             ZM_H2_UART_AUTOTUNE_PROBE_TIMEOUT_MS,
                             &refreshed);
    if (err == ESP_OK) {
        result.restart_required = refreshed.info.zigbee_restart_required;
    } else {
        ESP_LOGW(kTag,
                 "H2 status refresh after endpoint config sync failed: %s",
                 esp_err_to_name(err));
    }

    if (result.restart_required) {
        H2OtaAck restart_ack;
        result.restart_sequence = next_endpoint_sync_sequence();
        result.restart_err = h2_uart_send_restart(result.restart_sequence, 3000, &restart_ack);
        if (restart_ack.received && !restart_ack.message.empty()) {
            result.restart_message = restart_ack.message;
        }
        if (result.restart_err == ESP_OK) {
            result.restart_scheduled = true;
            if (result.restart_message.empty()) {
                result.restart_message = "restarting H2";
            }
            ESP_LOGI(kTag,
                     "H2 restart scheduled after endpoint config sync: seq=%u message=%s",
                     result.restart_sequence,
                     result.restart_message.c_str());
        } else {
            if (result.restart_message.empty()) {
                result.restart_message = std::string("H2 restart command failed: ") +
                                         esp_err_to_name(result.restart_err);
            }
            ESP_LOGW(kTag,
                     "H2 restart after endpoint config sync failed: seq=%u err=%s message=%s",
                     result.restart_sequence,
                     esp_err_to_name(result.restart_err),
                     result.restart_message.c_str());
        }
    }

    ESP_LOGI(kTag, "H2 endpoint config synced: %s", result.message.c_str());
    return result;
}

std::string h2_uart_query_diagnostics_to_json(const H2UartQueryDiagnostics &query)
{
    std::string body = "{\"sequence\":" + std::to_string(query.sequence) + ","
                       "\"baud\":" + std::to_string(query.baud) + ","
                       "\"txBytes\":" + std::to_string(query.tx_bytes) + ","
                       "\"rxReads\":" + std::to_string(query.rx_reads) + ","
                       "\"rxBytes\":" + std::to_string(query.rx_bytes) + ","
                       "\"frames\":" + std::to_string(query.frames) + ","
                       "\"matchingFrames\":" + std::to_string(query.matching_frames) + ","
                       "\"ignoredFrames\":" + std::to_string(query.ignored_frames) + ","
                       "\"unexpectedFrames\":" + std::to_string(query.unexpected_frames) + ","
                       "\"lastFrameType\":" + std::to_string(query.last_frame_type) + ","
                       "\"lastFramePayloadBytes\":" + std::to_string(query.last_frame_payload_bytes) + ","
                       "\"lastUnexpectedFrameType\":" + std::to_string(query.last_unexpected_frame_type) + ","
                       "\"lastUnexpectedFramePayloadBytes\":" + std::to_string(query.last_unexpected_payload_bytes) + ","
                       "\"rxMatchesTxPrefix\":" + (query.rx_matches_tx_prefix ? "true" : "false") + ","
                       "\"txHex\":\"" + zigbee_mirror::json_escape(query.tx_hex) + "\","
                       "\"rxFirstReadHex\":\"" + zigbee_mirror::json_escape(query.rx_first_read_hex) + "\","
                       "\"crcErrors\":" + std::to_string(query.crc_errors) + ","
                       "\"protocolErrors\":" + std::to_string(query.protocol_errors) + ","
                       "\"parseErrors\":" + std::to_string(query.parse_errors) + "}";
    return body;
}

bool h2_uart_query_saw_local_echo(const H2UartQueryDiagnostics &query)
{
    return query.unexpected_frames > 0 &&
           query.last_unexpected_frame_type == static_cast<uint32_t>(zigbee_mirror::FrameType::Control) &&
           query.last_unexpected_payload_bytes == 1 &&
           query.rx_matches_tx_prefix &&
           query.rx_bytes == query.tx_bytes;
}

std::string h2_status_unavailable_json(const std::string &transport,
                                       const std::string &message,
                                       const H2UartQueryDiagnostics *query = nullptr)
{
    std::string body = "{\"ok\":true,"
                       "\"transport\":\"" + zigbee_mirror::json_escape(transport) + "\","
                       "\"reachable\":false,"
                       "\"message\":\"" + zigbee_mirror::json_escape(message) + "\","
                       "\"uart\":" + h2_uart_config_to_json();
    if (query != nullptr) {
        body += ",\"query\":";
        body += h2_uart_query_diagnostics_to_json(*query);
    }
    body += "}";
    return body;
}

std::string zigbee_scan_network_to_json(const zigbee_mirror::ota_protocol::ZigbeeScanNetwork &network)
{
    char ext_pan[24] = {};
    std::snprintf(ext_pan,
                  sizeof(ext_pan),
                  "%02x:%02x:%02x:%02x:%02x:%02x:%02x:%02x",
                  network.extended_pan_id[7],
                  network.extended_pan_id[6],
                  network.extended_pan_id[5],
                  network.extended_pan_id[4],
                  network.extended_pan_id[3],
                  network.extended_pan_id[2],
                  network.extended_pan_id[1],
                  network.extended_pan_id[0]);

    return std::string("{\"panId\":") + std::to_string(static_cast<unsigned>(network.pan_id)) +
           ",\"panIdHex\":\"" + hex_u16(network.pan_id) +
           "\",\"extendedPanId\":\"" + ext_pan +
           "\",\"channel\":" + std::to_string(static_cast<unsigned>(network.channel)) +
           ",\"permitJoining\":" + (network.permit_joining ? "true" : "false") +
           ",\"routerCapacity\":" + (network.router_capacity ? "true" : "false") +
           ",\"endDeviceCapacity\":" + (network.end_device_capacity ? "true" : "false") + "}";
}

std::string zigbee_scan_to_json(const zigbee_mirror::ota_protocol::InfoPayload &info)
{
    std::string body = "{\"active\":" + std::string(info.zigbee_scan_active ? "true" : "false") +
                       ",\"channelMask\":" + std::to_string(info.zigbee_scan_channel_mask) +
                       ",\"channelMaskHex\":\"0x";
    char mask[9] = {};
    std::snprintf(mask, sizeof(mask), "%08lx", static_cast<unsigned long>(info.zigbee_scan_channel_mask));
    body += mask;
    body += "\",\"duration\":";
    body += std::to_string(static_cast<unsigned>(info.zigbee_scan_duration));
    body += ",\"startedMs\":";
    body += std::to_string(info.zigbee_scan_started_ms);
    body += ",\"completedMs\":";
    body += std::to_string(info.zigbee_scan_completed_ms);
    body += ",\"status\":";
    body += std::to_string(info.zigbee_scan_status);
    body += ",\"statusName\":\"";
    body += zigbee_mirror::json_escape(info.zigbee_scan_status_name.empty() ? "none" : info.zigbee_scan_status_name);
    body += "\",\"lastEvent\":\"";
    body += zigbee_mirror::json_escape(info.zigbee_scan_last_event);
    body += "\",\"networkCount\":";
    body += std::to_string(info.zigbee_scan_networks.size());
    body += ",\"networks\":[";
    for (size_t i = 0; i < info.zigbee_scan_networks.size(); ++i) {
        if (i != 0) {
            body += ",";
        }
        body += zigbee_scan_network_to_json(info.zigbee_scan_networks[i]);
    }
    body += "]}";
    return body;
}

size_t zigbee_active_endpoint_count(const zigbee_mirror::ota_protocol::InfoPayload &info)
{
    if (!info.zigbee_active_endpoints.empty()) {
        return info.zigbee_active_endpoints.size();
    }
    return info.zigbee_endpoint_id == 0 ? 0 : 1;
}

std::string zigbee_active_endpoints_to_json(const zigbee_mirror::ota_protocol::InfoPayload &info)
{
    std::string body = "[";
    if (!info.zigbee_active_endpoints.empty()) {
        for (size_t i = 0; i < info.zigbee_active_endpoints.size(); ++i) {
            if (i != 0) {
                body += ",";
            }
            body += std::to_string(static_cast<unsigned>(info.zigbee_active_endpoints[i]));
        }
    } else if (info.zigbee_endpoint_id != 0) {
        body += std::to_string(static_cast<unsigned>(info.zigbee_endpoint_id));
    }
    body += "]";
    return body;
}

std::string h2_status_online_json(const std::string &transport,
                                  const zigbee_mirror::ota_protocol::InfoPayload &info,
                                  const H2UartQueryDiagnostics &query)
{
    std::string body = "{\"ok\":true,"
                       "\"transport\":\"" + zigbee_mirror::json_escape(transport) + "\","
                       "\"reachable\":true,"
                       "\"message\":\"online\","
                       "\"uptimeMs\":" + std::to_string(info.uptime_ms) + ","
                       "\"firmware\":{"
                       "\"name\":\"" + zigbee_mirror::json_escape(info.firmware_name) + "\","
                       "\"version\":\"" + zigbee_mirror::json_escape(info.firmware_version) + "\","
                       "\"buildTimestamp\":\"" + zigbee_mirror::json_escape(info.build_timestamp) + "\","
                       "\"idf\":\"" + zigbee_mirror::json_escape(info.idf_version) + "\"},"
                       "\"ota\":{"
                       "\"active\":" + (info.ota_active ? "true" : "false") + ","
                       "\"written\":" + std::to_string(info.ota_written) + ","
                       "\"expectedSize\":" + std::to_string(info.ota_expected_size) + "},"
                       "\"endpointConfig\":{"
                       "\"count\":" + std::to_string(static_cast<unsigned>(info.endpoint_count)) + ","
                       "\"revision\":" + std::to_string(info.endpoint_config_revision) + "},"
                       "\"zigbee\":{"
                       "\"role\":\"" + zigbee_mirror::json_escape(info.zigbee_role.empty() ? "unknown" : info.zigbee_role) + "\","
                       "\"routingEnabled\":" + (info.zigbee_routing_enabled ? "true" : "false") + ","
                       "\"started\":" + (info.zigbee_started ? "true" : "false") + ","
                       "\"joined\":" + (info.zigbee_joined ? "true" : "false") + ","
                       "\"restartRequired\":" + (info.zigbee_restart_required ? "true" : "false") + ","
                       "\"waitingForConfig\":" + (info.zigbee_waiting_for_config ? "true" : "false") + ","
                       "\"activeEndpoint\":" + std::to_string(static_cast<unsigned>(info.zigbee_endpoint_id)) + ","
                       "\"activeEndpointCount\":" + std::to_string(zigbee_active_endpoint_count(info)) + ","
                       "\"activeEndpoints\":" + zigbee_active_endpoints_to_json(info) + ","
                       "\"commandsReceived\":" + std::to_string(info.zigbee_commands_received) + ","
                       "\"pairingRequested\":" + (info.zigbee_pairing_requested ? "true" : "false") + ","
                       "\"pairingActive\":" + (info.zigbee_pairing_active ? "true" : "false") + ","
                       "\"pairingWindowSeconds\":" + std::to_string(info.zigbee_pairing_window_s) + ","
                       "\"pairingRemainingSeconds\":" + std::to_string(info.zigbee_pairing_remaining_s) + ","
                       "\"factoryNew\":" + (info.zigbee_factory_new ? "true" : "false") + ","
                       "\"panId\":" + std::to_string(static_cast<unsigned>(info.zigbee_pan_id)) + ","
                       "\"channel\":" + std::to_string(static_cast<unsigned>(info.zigbee_channel)) + ","
                       "\"shortAddress\":" + std::to_string(static_cast<unsigned>(info.zigbee_short_address)) + ","
                       "\"lastSignal\":" + std::to_string(info.zigbee_last_signal) + ","
                       "\"lastStatus\":" + std::to_string(info.zigbee_last_status) + ","
                       "\"lastSignalName\":\"" + zigbee_mirror::json_escape(info.zigbee_last_signal_name) + "\","
                       "\"lastStatusName\":\"" + zigbee_mirror::json_escape(info.zigbee_last_status_name) + "\","
                       "\"lastEvent\":\"" + zigbee_mirror::json_escape(info.zigbee_last_event) + "\","
                       "\"scan\":" + zigbee_scan_to_json(info) + "},"
                       "\"uart\":" + h2_uart_config_to_json() + ","
                       "\"query\":" + h2_uart_query_diagnostics_to_json(query) + "}";
    return body;
}

esp_err_t send_json(httpd_req_t *req, const char *body)
{
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, body, HTTPD_RESP_USE_STRLEN);
}

esp_err_t auth_status_handler(httpd_req_t *req)
{
    const AuthConfig config = read_auth_config();
    const AuthSessionView session = config.configured ? auth_session_from_request(req) : AuthSessionView{};
    const std::string body = auth_status_json(config, session);
    return send_json(req, body.c_str());
}

esp_err_t auth_setup_handler(httpd_req_t *req)
{
    if (read_auth_config().configured) {
        httpd_resp_set_status(req, "409 Conflict");
        httpd_resp_sendstr(req, "admin password is already configured");
        return ESP_OK;
    }

    std::string body;
    if (read_request_body(req, kSmallJsonBodyLimit, &body) != ESP_OK) {
        return ESP_FAIL;
    }

    std::string password;
    std::string error;
    if (!parse_password_json(body, &password, &error) ||
        !auth_password_policy_ok(password, &error)) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, error.c_str());
        return ESP_FAIL;
    }

    const esp_err_t err = save_admin_password(password);
    if (err != ESP_OK) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, esp_err_to_name(err));
        return ESP_FAIL;
    }

    auth_record_login_result(true);
    const AuthSessionView session = create_auth_session();
    if (set_session_cookie_header(req, session) != ESP_OK) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "failed to create session cookie");
        return ESP_FAIL;
    }
    ESP_LOGI(kTag, "admin password configured; session opened token=%s active_sessions=%u",
             auth_token_preview(session.token).c_str(),
             static_cast<unsigned>(active_auth_session_count()));
    const std::string response = auth_status_json(read_auth_config(), session);
    return send_json(req, response.c_str());
}

esp_err_t auth_login_handler(httpd_req_t *req)
{
    if (!read_auth_config().configured) {
        httpd_resp_set_status(req, "409 Conflict");
        httpd_resp_sendstr(req, "admin setup required");
        return ESP_OK;
    }

    uint32_t remaining_seconds = 0;
    if (auth_login_locked(&remaining_seconds)) {
        httpd_resp_set_status(req, "429 Too Many Requests");
        const std::string message = "too many failed login attempts; retry in " +
                                    std::to_string(remaining_seconds) + " seconds";
        httpd_resp_sendstr(req, message.c_str());
        return ESP_OK;
    }

    std::string body;
    if (read_request_body(req, kSmallJsonBodyLimit, &body) != ESP_OK) {
        return ESP_FAIL;
    }

    std::string password;
    std::string error;
    if (!parse_password_json(body, &password, &error)) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, error.c_str());
        return ESP_FAIL;
    }

    if (!verify_admin_password(password)) {
        auth_record_login_result(false);
        httpd_resp_send_err(req, HTTPD_401_UNAUTHORIZED, "invalid password");
        return ESP_FAIL;
    }

    auth_record_login_result(true);
    const AuthSessionView session = create_auth_session();
    if (set_session_cookie_header(req, session) != ESP_OK) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "failed to create session cookie");
        return ESP_FAIL;
    }
    ESP_LOGI(kTag, "auth login ok: token=%s active_sessions=%u",
             auth_token_preview(session.token).c_str(),
             static_cast<unsigned>(active_auth_session_count()));
    const std::string response = auth_status_json(read_auth_config(), session);
    return send_json(req, response.c_str());
}

esp_err_t auth_logout_handler(httpd_req_t *req)
{
    destroy_auth_session(req);
    httpd_resp_set_hdr(req, "Set-Cookie", clear_session_cookie_header_value());
    return send_json(req, "{\"ok\":true,\"authenticated\":false}");
}

esp_err_t index_handler(httpd_req_t *req)
{
    const web_assets::Asset *asset = web_assets::find(req->uri);
    if (asset == nullptr && std::strncmp(req->uri, "/api/", 5) != 0) {
        asset = web_assets::find("/index.html");
    }

    if (asset == nullptr) {
        httpd_resp_send_err(req, HTTPD_404_NOT_FOUND, "not found");
        return ESP_FAIL;
    }

    httpd_resp_set_type(req, asset->content_type);
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, reinterpret_cast<const char *>(asset->data), asset->size);
}

std::string build_metadata_json()
{
    return "\"build\":{\"baseVersion\":\"" + std::string(ZM_FIRMWARE_BASE_VERSION) +
           "\",\"date\":\"" + ZM_BUILD_DATE +
           "\",\"time\":\"" + ZM_BUILD_TIME +
           "\",\"timestamp\":\"" + ZM_BUILD_TIMESTAMP +
           "\",\"compact\":\"" + ZM_BUILD_COMPACT + "\"}";
}

const char *json_bool(bool value)
{
    return value ? "true" : "false";
}

std::string json_string_or_null(const std::string &value)
{
    if (value.empty()) {
        return "null";
    }
    return "\"" + zigbee_mirror::json_escape(value) + "\"";
}

uint32_t query_u32_or(httpd_req_t *req, const char *key, uint32_t fallback)
{
    std::string value;
    if (!read_query_value(req, key, &value) || value.empty()) {
        return fallback;
    }

    char *end = nullptr;
    const unsigned long parsed = std::strtoul(value.c_str(), &end, 10);
    if (end == value.c_str()) {
        return fallback;
    }
    return static_cast<uint32_t>(parsed);
}

uint32_t request_header_u32_or(httpd_req_t *req, const char *key, uint32_t fallback)
{
    const size_t value_len = httpd_req_get_hdr_value_len(req, key);
    if (value_len == 0 || value_len > 31) {
        return fallback;
    }

    char value[32] = {};
    if (httpd_req_get_hdr_value_str(req, key, value, sizeof(value)) != ESP_OK) {
        return fallback;
    }

    char *end = nullptr;
    const unsigned long parsed = std::strtoul(value, &end, 10);
    if (end == value) {
        return fallback;
    }
    return static_cast<uint32_t>(parsed);
}

std::string web_logs_response_json(uint32_t since_sequence, size_t limit)
{
    uint32_t last_sequence = 0;
    const std::vector<WebLogSnapshotEntry> entries = web_log_snapshot(since_sequence, limit, &last_sequence);
    uint32_t active_streams = 0;
    portENTER_CRITICAL(&g_web_log_lock);
    active_streams = g_web_log_sse_clients;
    portEXIT_CRITICAL(&g_web_log_lock);

    std::string body;
    body.reserve(192 + entries.size() * 448);
    body += "{\"ok\":true,\"sinkEnabled\":";
    body += kWebLogSinkEnabled ? "true" : "false";
    body += ",\"sinkInstalled\":";
    body += g_web_log_sink_installed ? "true" : "false";
    body += ",\"activeStreams\":";
    body += std::to_string(active_streams);
    body += ",\"capacity\":";
    body += std::to_string(kWebLogCapacity);
    body += ",\"count\":";
    body += std::to_string(entries.size());
    body += ",\"since\":";
    body += std::to_string(since_sequence);
    body += ",\"firstSequence\":";
    body += std::to_string(entries.empty() ? 0 : entries.front().sequence);
    body += ",\"lastSequence\":";
    body += std::to_string(last_sequence);
    body += ",\"entries\":[";
    for (size_t i = 0; i < entries.size(); ++i) {
        const WebLogSnapshotEntry &entry = entries[i];
        if (i != 0) {
            body += ",";
        }
        body += "{\"sequence\":";
        body += std::to_string(entry.sequence);
        body += ",\"uptimeMs\":";
        body += std::to_string(entry.uptime_ms);
        body += ",\"line\":\"";
        body += zigbee_mirror::json_escape(entry.line);
        body += "\"}";
    }
    body += "]}";
    return body;
}

esp_err_t send_sse_chunk(httpd_req_t *req, const std::string &chunk)
{
    return httpd_resp_send_chunk(req, chunk.c_str(), static_cast<ssize_t>(chunk.size()));
}

void p4_logs_sse_task(void *arg)
{
    auto *client = static_cast<WebLogSseClient *>(arg);
    httpd_req_t *req = client != nullptr ? client->request : nullptr;
    uint32_t next_sequence = client != nullptr ? client->since_sequence : 0;

    esp_err_t err = req != nullptr ? ESP_OK : ESP_ERR_INVALID_ARG;
    if (err == ESP_OK) {
        httpd_resp_set_type(req, "text/event-stream");
        httpd_resp_set_hdr(req, "Cache-Control", "no-cache");
        httpd_resp_set_hdr(req, "Connection", "keep-alive");
        httpd_resp_set_hdr(req, "X-Accel-Buffering", "no");

        uint32_t last_sequence = 0;
        web_log_snapshot(0, 0, &last_sequence);
        std::string hello = "{\"ok\":true,\"sinkEnabled\":";
        hello += kWebLogSinkEnabled ? "true" : "false";
        hello += ",\"sinkInstalled\":";
        hello += g_web_log_sink_installed ? "true" : "false";
        hello += ",\"lastSequence\":";
        hello += std::to_string(last_sequence);
        hello += "}";
        err = send_sse_chunk(req,
                             web_log_sse_event("hello", hello));
    }

    const uint32_t started_ms = p4_uptime_ms();
    uint32_t last_heartbeat_ms = started_ms;
    while (err == ESP_OK && p4_uptime_ms() - started_ms < kWebLogSseMaxDurationMs) {
        uint32_t last_sequence = 0;
        const std::vector<WebLogSnapshotEntry> entries =
            web_log_snapshot(next_sequence, kWebLogCapacity, &last_sequence);

        if (!entries.empty() && next_sequence != 0 && entries.front().sequence > next_sequence + 1) {
            const std::string overflow =
                "{\"from\":" + std::to_string(next_sequence + 1) +
                ",\"to\":" + std::to_string(entries.front().sequence - 1) + "}";
            err = send_sse_chunk(req, web_log_sse_event("overflow", overflow));
        }

        for (const WebLogSnapshotEntry &entry : entries) {
            if (err != ESP_OK) {
                break;
            }
            err = send_sse_chunk(req, web_log_sse_event("log", web_log_entry_json(entry), entry.sequence));
            next_sequence = entry.sequence;
        }

        const uint32_t now_ms = p4_uptime_ms();
        if (err == ESP_OK && entries.empty() && now_ms - last_heartbeat_ms >= kWebLogSseHeartbeatMs) {
            err = httpd_resp_send_chunk(req, ": keepalive\n\n", HTTPD_RESP_USE_STRLEN);
            last_heartbeat_ms = now_ms;
        }

        if (err == ESP_OK) {
            vTaskDelay(pdMS_TO_TICKS(kWebLogSsePollMs));
        }
    }

    if (err == ESP_OK) {
        const std::string close_event =
            web_log_sse_event("close", "{\"reason\":\"refresh\",\"retryMs\":1000}");
        err = send_sse_chunk(req, close_event);
        if (err == ESP_OK) {
            httpd_resp_send_chunk(req, nullptr, 0);
        }
    }

    if (req != nullptr) {
        httpd_req_async_handler_complete(req);
    }
    web_log_sse_release_client();
    std::free(client);
    vTaskDelete(nullptr);
}

esp_err_t p4_logs_get_handler(httpd_req_t *req)
{
    if (require_api_auth(req) != ESP_OK) {
        return ESP_FAIL;
    }

    const uint32_t since_sequence = query_u32_or(req, "since", 0);
    const uint32_t requested_limit = query_u32_or(req, "limit", 120);
    const size_t limit = std::min(static_cast<size_t>(requested_limit), kWebLogCapacity);
    const std::string body = web_logs_response_json(since_sequence, limit);
    return send_json(req, body.c_str());
}

esp_err_t p4_logs_events_handler(httpd_req_t *req)
{
    if (require_api_auth(req) != ESP_OK) {
        return ESP_FAIL;
    }

    const uint32_t query_since = query_u32_or(req, "since", 0);
    const uint32_t last_event_id = request_header_u32_or(req, "Last-Event-ID", 0);
    const uint32_t since_sequence = std::max(query_since, last_event_id);

    if (!web_log_sse_acquire_client()) {
        httpd_resp_set_status(req, "503 Service Unavailable");
        httpd_resp_sendstr(req, "too many log streams");
        return ESP_OK;
    }

    httpd_req_t *async_req = nullptr;
    esp_err_t err = httpd_req_async_handler_begin(req, &async_req);
    if (err != ESP_OK) {
        web_log_sse_release_client();
        return err;
    }

    auto *client = static_cast<WebLogSseClient *>(std::calloc(1, sizeof(WebLogSseClient)));
    if (client == nullptr) {
        httpd_req_async_handler_complete(async_req);
        web_log_sse_release_client();
        return ESP_ERR_NO_MEM;
    }
    client->request = async_req;
    client->since_sequence = since_sequence;

    if (xTaskCreate(p4_logs_sse_task,
                    "p4_log_sse",
                    kWebLogSseTaskStackSize,
                    client,
                    tskIDLE_PRIORITY + 1,
                    nullptr) != pdPASS) {
        httpd_req_async_handler_complete(async_req);
        web_log_sse_release_client();
        std::free(client);
        return ESP_ERR_NO_MEM;
    }

    return ESP_OK;
}

bool device_mapping_state_capable(const zigbee_mirror::Mapping &mapping)
{
    return mapping.domain == zigbee_mirror::EntityDomain::Switch ||
           mapping.domain == zigbee_mirror::EntityDomain::Light ||
           mapping.domain == zigbee_mirror::EntityDomain::Sensor ||
           mapping.domain == zigbee_mirror::EntityDomain::BinarySensor;
}

bool device_mapping_controllable(const zigbee_mirror::Mapping &mapping)
{
    return mapping.domain == zigbee_mirror::EntityDomain::Switch ||
           mapping.domain == zigbee_mirror::EntityDomain::Light;
}

const char *h2_reported_state_source_name(zigbee_mirror::FrameType source)
{
    return source == zigbee_mirror::FrameType::ZigbeeCommand
               ? "zigbee_command"
               : "state_applied";
}

bool ha_state_fetch_succeeded(const HaStateFetchResult &result)
{
    return result.http.err == ESP_OK &&
           result.http.status >= 200 &&
           result.http.status < 300 &&
           result.matched;
}

std::string device_state_mapping_to_json(const zigbee_mirror::BridgeConfig &config,
                                         const zigbee_mirror::Mapping &mapping)
{
    const bool ha_configured = ha_config_ready(config);
    const bool state_capable = device_mapping_state_capable(mapping);
    const bool controllable = device_mapping_controllable(mapping);

    HaStateFetchResult state_result;
    bool attempted = false;
    if (ha_configured && state_capable) {
        attempted = true;
        state_result = ha_fetch_mapped_state(config, mapping.entity_id);
    }

    const bool state_loaded = attempted && ha_state_fetch_succeeded(state_result);
    const bool available = state_loaded && ha_state_is_available(state_result.state);
    const bool has_on_value = state_loaded && mapping_supports_onoff_state_report(mapping);
    const bool on_value = has_on_value && zigbee_mirror::is_truthy_ha_state(state_result.state.state);
    const bool zigbee_state_capable = device_mapping_controllable(mapping);
    const H2ReportedEndpointState h2_state = h2_reported_endpoint_state_snapshot(mapping.endpoint_id);
    const bool h2_reported = zigbee_state_capable && h2_state.valid;
    const int64_t now_us = esp_timer_get_time();
    const uint64_t h2_reported_at_ms = h2_reported && h2_state.received_at_us > 0
                                           ? static_cast<uint64_t>(h2_state.received_at_us / 1000LL)
                                           : 0;
    const uint64_t h2_age_ms = h2_reported && now_us >= h2_state.received_at_us
                                   ? static_cast<uint64_t>((now_us - h2_state.received_at_us) / 1000LL)
                                   : 0;
    const bool h2_stale = h2_reported && h2_age_ms > ZM_H2_STATE_STALE_AFTER_MS;
    const bool h2_sync_known = h2_reported && !h2_stale && has_on_value;
    const bool h2_synchronized = h2_sync_known && h2_state.on == on_value;
    const esp_err_t ha_err = attempted ? state_result.http.err : ESP_ERR_INVALID_STATE;
    const std::string ha_message = attempted
                                       ? state_result.http.message
                                       : (ha_configured ? "state is not supported for this mapping"
                                                        : "Home Assistant URL or token is not configured");

    std::string body = "{\"endpointId\":";
    body += std::to_string(static_cast<unsigned>(mapping.endpoint_id));
    body += ",\"domain\":\"";
    body += zigbee_mirror::json_escape(zigbee_mirror::to_string(mapping.domain));
    body += "\",\"sensorKind\":\"";
    body += zigbee_mirror::json_escape(zigbee_mirror::to_string(mapping.sensor_kind));
    body += "\",\"name\":\"";
    body += zigbee_mirror::json_escape(mapping.name);
    body += "\",\"entityId\":\"";
    body += zigbee_mirror::json_escape(mapping.entity_id);
    body += "\",\"stateCapable\":";
    body += json_bool(state_capable);
    body += ",\"controllable\":";
    body += json_bool(controllable);
    body += ",\"available\":";
    body += json_bool(available);
    body += ",\"state\":";
    body += (state_loaded ? json_string_or_null(state_result.state.state) : "null");
    body += ",\"on\":";
    body += (has_on_value ? json_bool(on_value) : "null");
    body += ",\"zigbee\":{\"supported\":";
    body += json_bool(zigbee_state_capable);
    body += ",\"reported\":";
    body += json_bool(h2_reported);
    body += ",\"state\":";
    body += h2_reported ? (h2_state.on ? "\"on\"" : "\"off\"") : "null";
    body += ",\"on\":";
    body += h2_reported ? json_bool(h2_state.on) : "null";
    body += ",\"sequence\":";
    body += h2_reported ? std::to_string(h2_state.sequence) : "null";
    body += ",\"reportedAtUptimeMs\":";
    body += h2_reported ? std::to_string(h2_reported_at_ms) : "null";
    body += ",\"ageMs\":";
    body += h2_reported ? std::to_string(h2_age_ms) : "null";
    body += ",\"stale\":";
    body += h2_reported ? json_bool(h2_stale) : "null";
    body += ",\"synchronized\":";
    body += h2_sync_known ? json_bool(h2_synchronized) : "null";
    body += ",\"source\":";
    body += h2_reported ? std::string("\"") + h2_reported_state_source_name(h2_state.source) + "\"" : "null";
    body += "}";
    body += ",\"ha\":{\"configured\":";
    body += json_bool(ha_configured);
    body += ",\"attempted\":";
    body += json_bool(attempted);
    body += ",\"ok\":";
    body += json_bool(state_loaded);
    body += ",\"status\":";
    body += std::to_string(state_result.http.status);
    body += ",\"err\":\"";
    body += zigbee_mirror::json_escape(esp_err_to_name(ha_err));
    body += "\",\"message\":";
    body += json_string_or_null(ha_message);
    body += ",\"usesConnectAddress\":";
    body += json_bool(state_result.http.uses_connect_address);
    body += "}}";
    return body;
}

std::string device_states_response_json(const zigbee_mirror::BridgeConfig &config)
{
    uint32_t state_capable_count = 0;
    uint32_t controllable_count = 0;
    std::string devices;
    devices.reserve(config.mappings.size() * 256);

    for (size_t index = 0; index < config.mappings.size(); ++index) {
        const zigbee_mirror::Mapping &mapping = config.mappings[index];
        if (device_mapping_state_capable(mapping)) {
            ++state_capable_count;
        }
        if (device_mapping_controllable(mapping)) {
            ++controllable_count;
        }
        if (index > 0) {
            devices += ",";
        }
        devices += device_state_mapping_to_json(config, mapping);
    }

    std::string body = "{\"ok\":true,\"haConfigured\":";
    body += json_bool(ha_config_ready(config));
    body += ",\"count\":";
    body += std::to_string(config.mappings.size());
    body += ",\"stateCapableCount\":";
    body += std::to_string(state_capable_count);
    body += ",\"controllableCount\":";
    body += std::to_string(controllable_count);
    body += ",\"devices\":[";
    body += devices;
    body += "]}";
    return body;
}

esp_err_t device_handler(httpd_req_t *req)
{
    if (require_api_auth(req, req->method != HTTP_GET) != ESP_OK) {
        return ESP_FAIL;
    }

    if (req->method == HTTP_GET) {
        const zigbee_mirror::BridgeConfig config = read_bridge_config();
        const std::string body = device_states_response_json(config);
        return send_json(req, body.c_str());
    }

    if (req->method != HTTP_POST) {
        httpd_resp_send_err(req, HTTPD_405_METHOD_NOT_ALLOWED, "method not allowed");
        return ESP_FAIL;
    }

    const zigbee_mirror::BridgeConfig config = read_bridge_config();
    if (!ha_config_ready(config)) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Home Assistant URL or token is not configured");
        return ESP_FAIL;
    }

    std::string body;
    if (read_request_body(req, kSmallJsonBodyLimit, &body) != ESP_OK) {
        return ESP_FAIL;
    }

    std::string entity_id;
    std::string state;
    if (!extract_json_string_field(body, "entityId", &entity_id) || entity_id.empty()) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "entityId is required");
        return ESP_FAIL;
    }
    if (!extract_json_string_field(body, "state", &state) || state.empty()) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "state is required");
        return ESP_FAIL;
    }

    std::transform(state.begin(), state.end(), state.begin(), [](unsigned char ch) {
        return static_cast<char>(std::tolower(ch));
    });

    const bool turn_on = state == "on" || state == "true" || state == "1";
    const bool turn_off = state == "off" || state == "false" || state == "0";
    if (!turn_on && !turn_off) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "state must be on or off");
        return ESP_FAIL;
    }

    zigbee_mirror::MirrorRegistry registry;
    std::string error;
    if (!registry.set_mappings(config.mappings, &error)) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, error.c_str());
        return ESP_FAIL;
    }

    const zigbee_mirror::Mapping *mapping = registry.find_by_entity(entity_id);
    if (mapping == nullptr) {
        httpd_resp_send_err(req, HTTPD_404_NOT_FOUND, "entity is not mapped");
        return ESP_FAIL;
    }
    if (!device_mapping_controllable(*mapping)) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "mapped entity is read-only");
        return ESP_FAIL;
    }

    zigbee_mirror::ZigbeeCommand command;
    command.endpoint_id = mapping->endpoint_id;
    command.has_onoff = true;
    command.on = turn_on;

    zigbee_mirror::HaServiceCall call;
    if (!registry.command_to_ha(command, &call, &error)) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, error.c_str());
        return ESP_FAIL;
    }

    ESP_LOGI(kTag,
             "UI device command dispatch: endpoint=%u -> %s.%s entity=%s",
             static_cast<unsigned>(mapping->endpoint_id),
             call.domain.c_str(),
             call.service.c_str(),
             call.entity_id.c_str());

    const HaHttpResult result = ha_call_service(config, call);
    if (result.err != ESP_OK || result.status < 200 || result.status >= 300) {
        ESP_LOGW(kTag,
                 "UI device command failed: endpoint=%u entity=%s err=%s status=%d message=%s",
                 static_cast<unsigned>(mapping->endpoint_id),
                 mapping->entity_id.c_str(),
                 esp_err_to_name(result.err),
                 result.status,
                 result.message.c_str());
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, result.message.c_str());
        return ESP_FAIL;
    }

    std::string response = "{\"ok\":true,\"message\":\"Device command sent to Home Assistant\",";
    response += "\"endpointId\":";
    response += std::to_string(static_cast<unsigned>(mapping->endpoint_id));
    response += ",\"entityId\":\"";
    response += zigbee_mirror::json_escape(mapping->entity_id);
    response += "\",\"requestedState\":\"";
    response += (turn_on ? "on" : "off");
    response += "\",\"service\":{\"domain\":\"";
    response += zigbee_mirror::json_escape(call.domain);
    response += "\",\"name\":\"";
    response += zigbee_mirror::json_escape(call.service);
    response += "\"},\"ha\":{\"status\":";
    response += std::to_string(result.status);
    response += ",\"message\":";
    response += json_string_or_null(result.message);
    response += "}}";
    return send_json(req, response.c_str());
}

std::string ip4_to_string(const esp_ip4_addr_t &address)
{
    char buffer[IP4ADDR_STRLEN_MAX] = {};
    std::snprintf(buffer, sizeof(buffer), IPSTR, IP2STR(&address));
    return buffer;
}

std::string mac_to_string(const std::array<uint8_t, 6> &mac)
{
    char buffer[18] = {};
    std::snprintf(buffer,
                  sizeof(buffer),
                  "%02x:%02x:%02x:%02x:%02x:%02x",
                  mac[0],
                  mac[1],
                  mac[2],
                  mac[3],
                  mac[4],
                  mac[5]);
    return buffer;
}

std::string dns_server_to_string(esp_netif_t *netif, esp_netif_dns_type_t type)
{
    esp_netif_dns_info_t dns = {};
    if (netif == nullptr || esp_netif_get_dns_info(netif, type, &dns) != ESP_OK) {
        return {};
    }
    if (dns.ip.type != ESP_IPADDR_TYPE_V4 || dns.ip.u_addr.ip4.addr == 0) {
        return {};
    }
    return ip4_to_string(dns.ip.u_addr.ip4);
}

std::string network_status_json()
{
    esp_netif_t *netif = g_eth.netif;
    const bool present = netif != nullptr;
    const bool up = present && esp_netif_is_netif_up(netif);

    std::string hostname;
    const char *hostname_ptr = nullptr;
    if (present && esp_netif_get_hostname(netif, &hostname_ptr) == ESP_OK && hostname_ptr != nullptr) {
        hostname = hostname_ptr;
    }

    std::string impl_name;
    char impl_name_buffer[8] = {};
    if (present && esp_netif_get_netif_impl_name(netif, impl_name_buffer) == ESP_OK) {
        impl_name = impl_name_buffer;
    }

    esp_netif_ip_info_t ip_info = {};
    const bool has_ipv4 = present && esp_netif_get_ip_info(netif, &ip_info) == ESP_OK && ip_info.ip.addr != 0;
    const bool ready = g_eth.link_up && has_ipv4;

    std::array<uint8_t, 6> mac = g_eth.mac_address;
    bool mac_configured = g_eth.mac_configured;
    if (present && esp_netif_get_mac(netif, mac.data()) == ESP_OK) {
        mac_configured = true;
    }

    const std::string mac_string = mac_configured ? mac_to_string(mac) : std::string();
    const std::string main_dns = dns_server_to_string(netif, ESP_NETIF_DNS_MAIN);
    const std::string backup_dns = dns_server_to_string(netif, ESP_NETIF_DNS_BACKUP);
    const std::string fallback_dns = dns_server_to_string(netif, ESP_NETIF_DNS_FALLBACK);

    return std::string("{\"ok\":true,"
                       "\"interface\":{\"present\":") +
           json_bool(present) +
           ",\"up\":" + json_bool(up) +
           ",\"name\":" + json_string_or_null(impl_name) +
           ",\"hostname\":" + json_string_or_null(hostname) + "},"
           "\"ethernet\":{\"started\":" + json_bool(g_eth.started) +
           ",\"linkUp\":" + json_bool(g_eth.link_up) +
           ",\"ipv4Ready\":" + json_bool(ready) +
           ",\"readyState\":" + json_string_or_null(ethernet_ready_state()) +
           ",\"mac\":" + json_string_or_null(mac_string) + "},"
           "\"ipv4\":{\"address\":" + (has_ipv4 ? json_string_or_null(ip4_to_string(ip_info.ip)) : "null") +
           ",\"netmask\":" + (has_ipv4 ? json_string_or_null(ip4_to_string(ip_info.netmask)) : "null") +
           ",\"gateway\":" + (has_ipv4 ? json_string_or_null(ip4_to_string(ip_info.gw)) : "null") + "},"
           "\"dns\":{\"main\":" + json_string_or_null(main_dns) +
           ",\"backup\":" + json_string_or_null(backup_dns) +
           ",\"fallback\":" + json_string_or_null(fallback_dns) + "}}";
}

esp_err_t health_handler(httpd_req_t *req)
{
    const std::string usb_mode = read_p4_usb_mode();
    const std::string h2_link_transport = read_h2_link_transport();
    const zigbee_mirror::BridgeConfig bridge_config = read_bridge_config();
    const bool ha_configured = ha_config_ready(bridge_config);
    const HaRuntimeStatus ha_runtime = ha_runtime_snapshot();
    const bool ha_runtime_connected = ha_runtime.state == HaRuntimeState::Connected &&
                                      ha_runtime.ws_connected &&
                                      ha_runtime.ws_authenticated &&
                                      ha_runtime.ws_subscribed;
    std::string ha_state = "not_configured";
    if (ha_configured) {
        if (ha_runtime_connected) {
            ha_state = "connected";
        } else if (ha_runtime.state == HaRuntimeState::NotConfigured) {
            ha_state = "configured";
        } else {
            ha_state = ha_runtime_state_name(ha_runtime.state);
        }
    }
    const std::string body = "{\"ok\":true,"
                             "\"role\":\"p4_host\","
                             "\"firmware\":\"" + std::string(ZM_FIRMWARE_NAME) + "\","
                             "\"version\":\"" + ZM_FIRMWARE_VERSION + "\","
                             "\"deviceName\":\"" + zigbee_mirror::json_escape(bridge_config.device_name) + "\","
                             "\"p4UsbMode\":\"" + zigbee_mirror::json_escape(usb_mode) + "\","
                             "\"p4UsbActiveMode\":\"" + zigbee_mirror::json_escape(g_usb.active_mode) + "\","
                             "\"p4UsbHostInstalled\":" + (g_usb.host_installed ? "true" : "false") + ","
                             "\"webLogSinkEnabled\":" + (kWebLogSinkEnabled ? "true" : "false") + ","
                             "\"h2LinkTransport\":\"" + zigbee_mirror::json_escape(h2_link_transport) + "\","
                             "\"h2Uart\":" + h2_uart_config_to_json() + ","
                             + build_metadata_json() + ","
                             "\"ha\":\"" + zigbee_mirror::json_escape(ha_state) + "\","
                             "\"haRuntime\":{\"configured\":" + json_bool(ha_configured) +
                             ",\"state\":\"" + zigbee_mirror::json_escape(ha_runtime_state_name(ha_runtime.state)) + "\""
                             ",\"connected\":" + json_bool(ha_runtime_connected) +
                             ",\"wsConnected\":" + json_bool(ha_runtime.ws_connected) +
                             ",\"wsAuthenticated\":" + json_bool(ha_runtime.ws_authenticated) +
                             ",\"wsSubscribed\":" + json_bool(ha_runtime.ws_subscribed) +
                             ",\"wsEvents\":" + std::to_string(ha_runtime.ws_events) +
                             ",\"wsReports\":" + std::to_string(ha_runtime.ws_reports) +
                             ",\"wsParseErrors\":" + std::to_string(ha_runtime.ws_parse_errors) +
                             ",\"wsErrors\":" + std::to_string(ha_runtime.ws_errors) +
                             ",\"updatedUptimeMs\":" + std::to_string(static_cast<unsigned long long>(ha_runtime.updated_at_us / 1000LL)) +
                             ",\"connectedUptimeMs\":" + std::to_string(static_cast<unsigned long long>(ha_runtime.connected_at_us / 1000LL)) +
                             ",\"lastMessageUptimeMs\":" + std::to_string(static_cast<unsigned long long>(ha_runtime.last_ws_message_us / 1000LL)) +
                             ",\"lastEventUptimeMs\":" + std::to_string(static_cast<unsigned long long>(ha_runtime.last_ws_event_us / 1000LL)) +
                             "},"
                             "\"zigbeeLink\":\"not_connected\"}";
    return send_json(req, body.c_str());
}

std::string network_response_json(const NetworkConfig &config)
{
    return std::string("{\"ok\":true,\"status\":") + network_status_json() +
           ",\"config\":" + network_config_response_json(config) + "}";
}

esp_err_t network_handler(httpd_req_t *req)
{
    if (require_api_auth(req, req->method != HTTP_GET) != ESP_OK) {
        return ESP_FAIL;
    }

    if (req->method == HTTP_GET) {
        const NetworkConfig config = read_network_config();
        const std::string body = network_response_json(config);
        return send_json(req, body.c_str());
    }

    if (req->method != HTTP_PUT) {
        httpd_resp_send_err(req, HTTPD_405_METHOD_NOT_ALLOWED, "method not allowed");
        return ESP_FAIL;
    }

    std::string body;
    if (read_request_body(req, kNetworkConfigJsonBodyLimit, &body) != ESP_OK) {
        return ESP_FAIL;
    }

    NetworkConfig config = read_network_config();
    std::string error;
    if (!apply_network_config_json(body, &config, &error)) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, error.c_str());
        return ESP_FAIL;
    }

    const esp_err_t err = save_network_config(config);
    if (err != ESP_OK) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, esp_err_to_name(err));
        return ESP_FAIL;
    }
    ESP_LOGI(kTag,
             "network config saved: mode=%s hostname=%s ipv4=%s dns=%s/%s/%s",
             config.mode.c_str(),
             config.hostname.empty() ? "(default)" : config.hostname.c_str(),
             config.mode == kNetworkModeStatic ? config.ipv4_address.c_str() : "(dhcp)",
             config.dns_main.empty() ? "(empty)" : config.dns_main.c_str(),
             config.dns_backup.empty() ? "(empty)" : config.dns_backup.c_str(),
             config.dns_fallback.empty() ? "(empty)" : config.dns_fallback.c_str());

    const std::string response = network_response_json(config);
    return send_json(req, response.c_str());
}

std::string config_backup_response_json()
{
    const zigbee_mirror::BridgeConfig bridge_config = read_bridge_config();
    const NetworkConfig network_config = read_network_config();
    const MqttConfig mqtt_config = read_mqtt_config();
    const std::string h2_transport = read_h2_link_transport();

    std::string body;
    body.reserve(1024 + bridge_config.home_assistant.ca_cert_pem.size() +
                 bridge_config.home_assistant.token.size() + mqtt_config.password.size() +
                 mqtt_config.ca_cert_pem.size());
    body += "{\"ok\":true,\"kind\":\"zigbee-mirror-config-backup\",\"schemaVersion\":1";
    body += ",\"firmware\":{\"name\":\"";
    body += zigbee_mirror::json_escape(ZM_FIRMWARE_NAME);
    body += "\",\"version\":\"";
    body += zigbee_mirror::json_escape(ZM_FIRMWARE_VERSION);
    body += "\",\"idf\":\"";
    body += zigbee_mirror::json_escape(esp_get_idf_version());
    body += "\"},";
    body += build_metadata_json();
    body += ",\"config\":{\"bridge\":";
    body += zigbee_mirror::config_to_backup_json(bridge_config);
    body += ",\"h2Link\":{\"transport\":\"";
    body += zigbee_mirror::json_escape(h2_transport);
    body += "\"},\"network\":";
    body += network_config_to_json(network_config);
    body += ",\"mqtt\":";
    body += mqtt_config_to_json(mqtt_config, true);
    body += "}}";
    return body;
}

esp_err_t config_backup_handler(httpd_req_t *req)
{
    if (require_api_auth(req) != ESP_OK) {
        return ESP_FAIL;
    }

    const std::string body = config_backup_response_json();
    return send_json(req, body.c_str());
}

esp_err_t p4_usb_mode_get_handler(httpd_req_t *req)
{
    if (require_api_auth(req) != ESP_OK) {
        return ESP_FAIL;
    }

    const std::string body = usb_mode_to_json(read_p4_usb_mode());
    return send_json(req, body.c_str());
}

esp_err_t p4_usb_mode_put_handler(httpd_req_t *req)
{
    if (require_api_auth(req, true) != ESP_OK) {
        return ESP_FAIL;
    }

    std::string body;
    if (read_request_body(req, kSmallJsonBodyLimit, &body) != ESP_OK) {
        return ESP_FAIL;
    }

    std::string mode;
    if (!extract_json_string_field(body, "mode", &mode)) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "missing mode");
        return ESP_FAIL;
    }

    if (!is_supported_usb_mode(mode)) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "unsupported mode");
        return ESP_FAIL;
    }

    const esp_err_t err = write_p4_usb_mode(mode);
    if (err != ESP_OK) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, esp_err_to_name(err));
        return ESP_FAIL;
    }

    ESP_LOGI(kTag, "configured P4 USB mode: %s", mode.c_str());
    const std::string response = usb_mode_to_json(mode);
    return send_json(req, response.c_str());
}

esp_err_t h2_link_config_get_handler(httpd_req_t *req)
{
    if (require_api_auth(req) != ESP_OK) {
        return ESP_FAIL;
    }

    const std::string body = h2_link_config_to_json(read_h2_link_transport());
    return send_json(req, body.c_str());
}

esp_err_t h2_link_config_put_handler(httpd_req_t *req)
{
    if (require_api_auth(req, true) != ESP_OK) {
        return ESP_FAIL;
    }

    std::string body;
    if (read_request_body(req, kSmallJsonBodyLimit, &body) != ESP_OK) {
        return ESP_FAIL;
    }

    std::string transport;
    if (!extract_json_string_field(body, "transport", &transport)) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "missing transport");
        return ESP_FAIL;
    }

    if (!is_supported_h2_link_transport(transport)) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "unsupported transport");
        return ESP_FAIL;
    }

    const esp_err_t err = write_h2_link_transport(transport);
    if (err != ESP_OK) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, esp_err_to_name(err));
        return ESP_FAIL;
    }

    ESP_LOGI(kTag, "configured H2 link transport: %s", transport.c_str());
    const std::string response = h2_link_config_to_json(transport);
    return send_json(req, response.c_str());
}

uint16_t next_h2_status_sequence()
{
    static uint16_t status_sequence = 2000;
    const uint16_t sequence = status_sequence++;
    if (status_sequence < 2000) {
        status_sequence = 2000;
    }
    return sequence;
}

bool h2_status_needs_endpoint_resync(const zigbee_mirror::ota_protocol::InfoPayload &info,
                                     const zigbee_mirror::BridgeConfig &config)
{
    if (config.mappings.empty()) {
        return false;
    }

    const uint32_t expected_count = static_cast<uint32_t>(std::min<size_t>(config.mappings.size(), 255));
    return info.zigbee_waiting_for_config ||
           static_cast<uint32_t>(info.endpoint_count) != expected_count;
}

esp_err_t h2_status_get_handler(httpd_req_t *req)
{
    if (require_api_auth(req) != ESP_OK) {
        return ESP_FAIL;
    }

    const std::string transport = read_h2_link_transport();
    if (transport != kH2LinkTransportUartGpio) {
        update_h2_telemetry(nullptr, "H2 status requires uart_gpio transport");
        const std::string body = h2_status_unavailable_json(transport, "H2 status requires uart_gpio transport");
        return send_json(req, body.c_str());
    }

    if (!g_h2_uart.installed) {
        update_h2_telemetry(nullptr, "H2 UART runtime is not active");
        const std::string body = h2_status_unavailable_json(transport, "H2 UART runtime is not active");
        return send_json(req, body.c_str());
    }

    H2RuntimeInfo status;
    {
        H2UartLockGuard lock;
        if (!lock.take(ZM_H2_UART_STATUS_LOCK_TIMEOUT_MS)) {
            const std::string body = h2_status_unavailable_json(transport, "H2 UART is busy");
            return send_json(req, body.c_str());
        }

        uart_flush_input(h2_uart_port());

        const uint16_t sequence = next_h2_status_sequence();
        const esp_err_t err = h2_uart_autotune_query_info(sequence, ZM_H2_UART_AUTOTUNE_PROBE_TIMEOUT_MS, &status);
        if (err != ESP_OK) {
            std::string message = status.message.empty() ? esp_err_to_name(err) : status.message;
            if (err == ESP_ERR_TIMEOUT) {
                message = "H2 did not respond";
                if (h2_uart_query_saw_local_echo(status.query)) {
                    message = "P4 UART RX received its own request; check GPIO20/GPIO21 short or H2 TX wiring";
                }
            }
            g_h2_uart.last_query_valid = true;
            g_h2_uart.last_query_reachable = false;
            g_h2_uart.last_query_message = message;
            g_h2_uart.last_query = status.query;
            update_h2_telemetry(nullptr, message);
            const std::string body = h2_status_unavailable_json(transport, message, &status.query);
            return send_json(req, body.c_str());
        }
    }

    const zigbee_mirror::BridgeConfig config = read_bridge_config();
    if (h2_status_needs_endpoint_resync(status.info, config)) {
        ESP_LOGI(kTag,
                 "H2 endpoint config is out of sync; status_count=%u expected=%u waiting=%s",
                 static_cast<unsigned>(status.info.endpoint_count),
                 static_cast<unsigned>(std::min<size_t>(config.mappings.size(), 255)),
                 status.info.zigbee_waiting_for_config ? "true" : "false");
        const H2EndpointSyncResult sync = h2_uart_sync_endpoint_config(config.mappings);
        if (sync.ok) {
            ESP_LOGI(kTag,
                     "H2 endpoint config resynced during status query: mappings=%lu seq=%u message=%s",
                     static_cast<unsigned long>(sync.mapping_count),
                     sync.sequence,
                     sync.message.c_str());

            if (!sync.restart_scheduled) {
                H2UartLockGuard lock;
                if (lock.take(1000)) {
                    uart_flush_input(h2_uart_port());
                    H2RuntimeInfo refreshed;
                    const esp_err_t err = h2_uart_autotune_query_info(next_h2_status_sequence(),
                                                                      ZM_H2_UART_AUTOTUNE_PROBE_TIMEOUT_MS,
                                                                      &refreshed);
                    if (err == ESP_OK) {
                        status = std::move(refreshed);
                    } else {
                        ESP_LOGW(kTag,
                                 "H2 status refresh after endpoint resync failed: %s",
                                 esp_err_to_name(err));
                    }
                } else {
                    ESP_LOGW(kTag, "H2 status refresh after endpoint resync skipped: UART busy");
                }
            } else {
                ESP_LOGI(kTag, "H2 status refresh after endpoint resync skipped: H2 restart scheduled");
            }
        } else {
            ESP_LOGW(kTag,
                     "H2 endpoint config resync during status query failed: skipped=%s attempted=%s err=%s message=%s",
                     sync.skipped ? "true" : "false",
                     sync.attempted ? "true" : "false",
                     esp_err_to_name(sync.err),
                     sync.message.c_str());
        }
    }

    g_h2_uart.last_query_valid = true;
    g_h2_uart.last_query_reachable = true;
    g_h2_uart.last_query_message = status.message;
    g_h2_uart.last_query = status.query;
    update_h2_telemetry(&status.info);
    const std::string body = h2_status_online_json(transport, status.info, status.query);
    return send_json(req, body.c_str());
}

enum class ZigbeeControlAction {
    Pair,
    Scan,
    Leave,
    Rejoin,
};

const char *zigbee_control_action_name(ZigbeeControlAction action)
{
    switch (action) {
    case ZigbeeControlAction::Pair:
        return "pair";
    case ZigbeeControlAction::Scan:
        return "scan";
    case ZigbeeControlAction::Leave:
        return "leave";
    case ZigbeeControlAction::Rejoin:
        return "rejoin";
    }
    return "unknown";
}

bool parse_zigbee_control_action(const std::string &value, ZigbeeControlAction *action)
{
    if (value == "pair") {
        *action = ZigbeeControlAction::Pair;
        return true;
    }
    if (value == "scan") {
        *action = ZigbeeControlAction::Scan;
        return true;
    }
    if (value == "leave" || value == "disconnect") {
        *action = ZigbeeControlAction::Leave;
        return true;
    }
    if (value == "rejoin" || value == "reconnect") {
        *action = ZigbeeControlAction::Rejoin;
        return true;
    }
    return false;
}

uint16_t next_zigbee_control_sequence()
{
    static uint16_t zigbee_control_sequence = 5000;
    const uint16_t sequence = zigbee_control_sequence++;
    if (zigbee_control_sequence < 5000) {
        zigbee_control_sequence = 5000;
    }
    return sequence;
}

esp_err_t zigbee_handler(httpd_req_t *req)
{
    if (require_api_auth(req, true) != ESP_OK) {
        return ESP_FAIL;
    }

    if (req->method != HTTP_POST) {
        httpd_resp_send_err(req, HTTPD_405_METHOD_NOT_ALLOWED, "method not allowed");
        return ESP_FAIL;
    }

    std::string action_value;
    if (!read_query_value(req, "action", &action_value) || action_value.empty()) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "missing action");
        return ESP_FAIL;
    }

    ZigbeeControlAction action = ZigbeeControlAction::Pair;
    if (!parse_zigbee_control_action(action_value, &action)) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "unsupported action");
        return ESP_FAIL;
    }

    const std::string transport = read_h2_link_transport();
    if (transport != kH2LinkTransportUartGpio) {
        ESP_LOGW(kTag, "Zigbee action rejected: action=%s transport=%s",
                 zigbee_control_action_name(action),
                 transport.c_str());
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Zigbee control requires uart_gpio H2 transport");
        return ESP_FAIL;
    }

    if (!g_h2_uart.installed) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "H2 UART runtime is not active");
        return ESP_FAIL;
    }

    H2UartLockGuard lock;
    if (!lock.take(1000)) {
        httpd_resp_set_status(req, "503 Service Unavailable");
        httpd_resp_sendstr(req, "H2 UART is busy");
        return ESP_FAIL;
    }

    uart_flush_input(h2_uart_port());

    const uint16_t probe_sequence = next_zigbee_control_sequence();
    const uint16_t action_sequence = next_zigbee_control_sequence();

    H2RuntimeInfo status;
    esp_err_t err = h2_uart_autotune_query_info(probe_sequence,
                                                ZM_H2_UART_AUTOTUNE_PROBE_TIMEOUT_MS,
                                                &status);
    if (err != ESP_OK) {
        std::string message = status.message.empty() ? esp_err_to_name(err) : status.message;
        if (err == ESP_ERR_TIMEOUT && h2_uart_query_saw_local_echo(status.query)) {
            message = "P4 UART RX received its own Zigbee control probe; check H2 TX wiring";
        }
        httpd_resp_set_status(req, "504 Gateway Timeout");
        httpd_resp_sendstr(req, message.c_str());
        return ESP_FAIL;
    }

    if ((action == ZigbeeControlAction::Pair || action == ZigbeeControlAction::Rejoin) &&
        status.info.zigbee_restart_required) {
        httpd_resp_set_status(req, "409 Conflict");
        httpd_resp_sendstr(req, "Restart H2 to rebuild Zigbee endpoints before pairing");
        return ESP_FAIL;
    }

    H2OtaAck ack;
    switch (action) {
    case ZigbeeControlAction::Pair:
        err = h2_uart_send_zigbee_pair(action_sequence, kZigbeePairingWindowSeconds, 3000, &ack);
        break;
    case ZigbeeControlAction::Scan:
        err = h2_uart_send_zigbee_scan(action_sequence,
                                       kZigbeeAllChannelsMask,
                                       kZigbeeDiagnosticScanDuration,
                                       3000,
                                       &ack);
        break;
    case ZigbeeControlAction::Leave:
        err = h2_uart_send_zigbee_leave(action_sequence, 3000, &ack);
        break;
    case ZigbeeControlAction::Rejoin:
        err = h2_uart_send_zigbee_rejoin(action_sequence, kZigbeePairingWindowSeconds, 3000, &ack);
        break;
    }

    if (err != ESP_OK) {
        const std::string message = ack.received && !ack.message.empty()
                                        ? ack.message
                                        : std::string("H2 Zigbee command failed: ") + esp_err_to_name(err);
        if (ack.received) {
            httpd_resp_set_status(req, "409 Conflict");
            httpd_resp_sendstr(req, message.c_str());
        } else {
            httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, message.c_str());
        }
        return ESP_FAIL;
    }

    std::string body = "{\"ok\":true,"
                       "\"transport\":\"" + zigbee_mirror::json_escape(transport) + "\","
                       "\"action\":\"" + zigbee_control_action_name(action) + "\","
                       "\"sequence\":" + std::to_string(action_sequence);
    if (action == ZigbeeControlAction::Pair || action == ZigbeeControlAction::Rejoin) {
        body += ",\"windowSeconds\":";
        body += std::to_string(kZigbeePairingWindowSeconds);
    }
    if (action == ZigbeeControlAction::Scan) {
        body += ",\"channelMask\":";
        body += std::to_string(kZigbeeAllChannelsMask);
        body += ",\"duration\":";
        body += std::to_string(static_cast<unsigned>(kZigbeeDiagnosticScanDuration));
    }
    body += ",\"message\":\"";
    body += zigbee_mirror::json_escape(ack.message.empty() ? "Zigbee command accepted" : ack.message);
    body += "\"}";
    return send_json(req, body.c_str());
}

esp_err_t p4_usb_devices_get_handler(httpd_req_t *req)
{
    if (require_api_auth(req) != ESP_OK) {
        return ESP_FAIL;
    }

    if (!g_usb.host_installed) {
        std::string body = "{\"hostInstalled\":false,"
                           "\"activeMode\":\"" + zigbee_mirror::json_escape(g_usb.active_mode) + "\","
                           "\"numDevices\":0,"
                           "\"numClients\":0,"
                           "\"devices\":[],"
                           "\"message\":\"P4 USB host is not active\"}";
        return send_json(req, body.c_str());
    }

    usb_host_lib_info_t lib_info = {};
    esp_err_t err = usb_host_lib_info(&lib_info);
    if (err != ESP_OK) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, esp_err_to_name(err));
        return ESP_FAIL;
    }

    uint8_t addresses[kUsbDeviceAddressListSize] = {};
    int address_count = 0;
    err = usb_host_device_addr_list_fill(kUsbDeviceAddressListSize, addresses, &address_count);
    if (err != ESP_OK) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, esp_err_to_name(err));
        return ESP_FAIL;
    }

    usb_host_client_config_t client_config = {};
    client_config.is_synchronous = false;
    client_config.max_num_event_msg = 4;
    client_config.async.client_event_callback = usb_diag_client_event_cb;
    client_config.async.callback_arg = nullptr;

    usb_host_client_handle_t client = nullptr;
    err = usb_host_client_register(&client_config, &client);
    if (err != ESP_OK) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, esp_err_to_name(err));
        return ESP_FAIL;
    }

    std::string body = "{\"hostInstalled\":true,"
                       "\"activeMode\":\"" + zigbee_mirror::json_escape(g_usb.active_mode) + "\","
                       "\"numDevices\":" + std::to_string(lib_info.num_devices) + ","
                       "\"numClients\":" + std::to_string(lib_info.num_clients) + ","
                       "\"addressListLimit\":" + std::to_string(kUsbDeviceAddressListSize) + ","
                       "\"addressesReturned\":" + std::to_string(address_count) + ","
                       "\"truncated\":" + (lib_info.num_devices > address_count ? "true" : "false") + ","
                       "\"devices\":[";

    for (int i = 0; i < address_count; ++i) {
        if (i != 0) {
            body += ",";
        }

        usb_device_handle_t device = nullptr;
        err = usb_host_device_open(client, addresses[i], &device);
        if (err != ESP_OK) {
            body += usb_device_open_error_to_json(addresses[i], err);
            continue;
        }

        body += usb_device_to_json(device, addresses[i]);

        err = usb_host_device_close(client, device);
        if (err != ESP_OK) {
            ESP_LOGW(kTag, "USB diagnostic device close failed for address %u: %s", addresses[i], esp_err_to_name(err));
        }
    }

    body += "]}";

    err = usb_host_client_deregister(client);
    if (err != ESP_OK) {
        ESP_LOGW(kTag, "USB diagnostic client deregister failed: %s", esp_err_to_name(err));
    }

    return send_json(req, body.c_str());
}

esp_err_t config_handler(httpd_req_t *req)
{
    if (require_api_auth(req) != ESP_OK) {
        return ESP_FAIL;
    }

    const zigbee_mirror::BridgeConfig config = read_bridge_config();
    const std::string json = bridge_config_response_json(config);
    return send_json(req, json.c_str());
}

esp_err_t config_put_handler(httpd_req_t *req)
{
    if (require_api_auth(req, true) != ESP_OK) {
        return ESP_FAIL;
    }

    std::string body;
    if (read_request_body(req, kConfigJsonBodyLimit, &body) != ESP_OK) {
        return ESP_FAIL;
    }

    zigbee_mirror::BridgeConfig config = read_bridge_config();
    std::string error;
    if (!zigbee_mirror::apply_bridge_config_json(body, &config, &error)) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, error.c_str());
        return ESP_FAIL;
    }

    const esp_err_t err = save_bridge_config(config);
    if (err != ESP_OK) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, esp_err_to_name(err));
        return ESP_FAIL;
    }
    clear_ha_confirmed_endpoint_states();

    ESP_LOGI(kTag,
             "bridge config saved: device=%s setup=%s ha_url=%s ha_connect=%s token=%s tls=%s ws_tls=%s ca=%s mappings=%u",
             config.device_name.c_str(),
             config.setup_completed ? "complete" : "required",
             config.home_assistant.url.empty() ? "(empty)" : "(configured)",
             config.home_assistant.connect_address.empty() ? "(empty)" : "(configured)",
             config.home_assistant.token_configured ? "configured" : "missing",
             config.home_assistant.tls_mode.c_str(),
             config.home_assistant.websocket_tls_mode.empty()
                 ? "inherit"
                 : config.home_assistant.websocket_tls_mode.c_str(),
             config.home_assistant.ca_cert_configured ? "configured" : "missing",
             static_cast<unsigned>(config.mappings.size()));

    const std::string json = bridge_config_response_json(config);
    return send_json(req, json.c_str());
}

esp_err_t mappings_put_handler(httpd_req_t *req)
{
    if (require_api_auth(req, true) != ESP_OK) {
        return ESP_FAIL;
    }

    std::string body;
    if (read_request_body(req, kConfigJsonBodyLimit, &body) != ESP_OK) {
        return ESP_FAIL;
    }

    std::vector<zigbee_mirror::Mapping> mappings;
    std::string error;
    if (!zigbee_mirror::parse_mappings_json(body, &mappings, &error)) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, error.c_str());
        return ESP_FAIL;
    }

    zigbee_mirror::BridgeConfig config = read_bridge_config();
    config.mappings = std::move(mappings);
    const esp_err_t err = save_bridge_config(config);
    if (err != ESP_OK) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, esp_err_to_name(err));
        return ESP_FAIL;
    }
    clear_ha_confirmed_endpoint_states();

    ESP_LOGI(kTag, "bridge mappings saved: %u", static_cast<unsigned>(config.mappings.size()));

    const H2EndpointSyncResult sync = h2_uart_sync_endpoint_config(config.mappings);
    if (sync.ok) {
        ESP_LOGI(kTag,
                 "bridge mappings synced to H2: mappings=%lu seq=%u message=%s",
                 static_cast<unsigned long>(sync.mapping_count),
                 sync.sequence,
                 sync.message.c_str());
    } else {
        ESP_LOGW(kTag,
                 "bridge mappings saved but H2 sync not complete: skipped=%s attempted=%s err=%s message=%s",
                 sync.skipped ? "true" : "false",
                 sync.attempted ? "true" : "false",
                 esp_err_to_name(sync.err),
                 sync.message.c_str());
    }

    const std::string json = mappings_response_json(config.mappings, &sync);
    return send_json(req, json.c_str());
}

esp_err_t ha_connect_test_handler(httpd_req_t *req)
{
    if (require_api_auth(req, true) != ESP_OK) {
        return ESP_FAIL;
    }

    const zigbee_mirror::BridgeConfig config = read_bridge_config();
    const bool configured = ha_config_ready(config);
    HaHttpResult result;
    if (configured) {
        result = ha_rest_get(config, "/api/", kSmallJsonBodyLimit);
    } else {
        result.err = ESP_ERR_INVALID_STATE;
        result.message = "Home Assistant URL or token is not configured";
    }

    const std::string json = ha_connect_test_response_json(result, configured);
    return send_json(req, json.c_str());
}

esp_err_t send_ha_entities_response(httpd_req_t *req,
                                    const std::string &domain_value,
                                    const HaEntitiesFetchResult &result)
{
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");

    std::string header;
    header.reserve(192);
    header += "{\"ok\":true,\"domain\":\"";
    header += zigbee_mirror::json_escape(domain_value);
    header += "\",\"count\":";
    header += std::to_string(result.entities.size());
    header += ",\"sourceBodyBytes\":";
    header += std::to_string(result.source_bytes);
    header += ",\"parsedObjects\":";
    header += std::to_string(result.parsed_objects);
    header += ",\"matchedObjects\":";
    header += std::to_string(result.matched_objects);
    header += ",\"entities\":[";

    esp_err_t err = httpd_resp_send_chunk(req, header.c_str(), header.size());
    if (err != ESP_OK) {
        return err;
    }

    for (size_t i = 0; i < result.entities.size(); ++i) {
        if (i != 0) {
            err = httpd_resp_send_chunk(req, ",", 1);
            if (err != ESP_OK) {
                return err;
            }
        }

        const std::string entity_json = zigbee_mirror::ha_entity_to_json(result.entities[i]);
        err = httpd_resp_send_chunk(req, entity_json.c_str(), entity_json.size());
        if (err != ESP_OK) {
            return err;
        }
    }

    err = httpd_resp_send_chunk(req, "]}", 2);
    if (err != ESP_OK) {
        return err;
    }
    return httpd_resp_send_chunk(req, nullptr, 0);
}

esp_err_t ha_entities_get_handler(httpd_req_t *req)
{
    if (require_api_auth(req) != ESP_OK) {
        return ESP_FAIL;
    }

    std::string domain_value;
    const bool has_domain = read_query_value(req, "domain", &domain_value);
    if (!has_domain || domain_value.empty()) {
        domain_value = "all";
    }

    zigbee_mirror::EntityDomain domain = zigbee_mirror::EntityDomain::Unknown;
    const bool all_domains = domain_value == "all";
    if (!all_domains) {
        domain = zigbee_mirror::parse_entity_domain(domain_value);
    }
    if (!all_domains && domain == zigbee_mirror::EntityDomain::Unknown) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "unsupported domain");
        return ESP_FAIL;
    }

    const zigbee_mirror::BridgeConfig config = read_bridge_config();
    if (!ha_config_ready(config)) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Home Assistant URL or token is not configured");
        return ESP_FAIL;
    }

    const HaEntitiesFetchResult result = ha_fetch_entities(config, domain);
    if (result.http.err != ESP_OK || result.http.status < 200 || result.http.status >= 300) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, result.http.message.c_str());
        return ESP_FAIL;
    }

    return send_ha_entities_response(req, domain_value, result);
}

const char *ota_state_to_string(esp_ota_img_states_t state)
{
    switch (state) {
    case ESP_OTA_IMG_NEW:
        return "new";
    case ESP_OTA_IMG_PENDING_VERIFY:
        return "pending_verify";
    case ESP_OTA_IMG_VALID:
        return "valid";
    case ESP_OTA_IMG_INVALID:
        return "invalid";
    case ESP_OTA_IMG_ABORTED:
        return "aborted";
    case ESP_OTA_IMG_UNDEFINED:
        return "undefined";
    default:
        return "unknown";
    }
}

const char *p4_running_state_to_string(const esp_partition_t *running)
{
    if (running == nullptr) {
        return "unavailable";
    }

    esp_ota_img_states_t ota_state = ESP_OTA_IMG_UNDEFINED;
    if (esp_ota_get_state_partition(running, &ota_state) == ESP_OK) {
        return ota_state_to_string(ota_state);
    }

    if (running->subtype == ESP_PARTITION_SUBTYPE_APP_FACTORY) {
        return "factory";
    }

    return "unavailable";
}

std::string partition_to_json(const char *name, const esp_partition_t *partition)
{
    if (partition == nullptr) {
        return std::string("\"") + name + "\":null";
    }

    return std::string("\"") + name + "\":{\"label\":\"" + partition->label +
           "\",\"address\":" + std::to_string(partition->address) +
           ",\"size\":" + std::to_string(partition->size) + "}";
}

esp_err_t ota_status_handler(httpd_req_t *req)
{
    if (require_api_auth(req) != ESP_OK) {
        return ESP_FAIL;
    }

    const esp_app_desc_t *app = esp_app_get_description();
    const esp_partition_t *running = esp_ota_get_running_partition();
    const esp_partition_t *boot = esp_ota_get_boot_partition();
    const esp_partition_t *next = esp_ota_get_next_update_partition(nullptr);

    const char *state = p4_running_state_to_string(running);

    std::string body = "{\"app\":{\"project\":\"" + std::string(app->project_name) +
                       "\",\"firmware\":\"" + ZM_FIRMWARE_NAME +
                       "\",\"version\":\"" + app->version +
                       "\",\"idf\":\"" + app->idf_ver +
                       "\"}," + build_metadata_json() +
                       ",\"state\":\"" + state + "\"," +
                       partition_to_json("running", running) + "," +
                       partition_to_json("boot", boot) + "," +
                       partition_to_json("next", next) + "}";
    return send_json(req, body.c_str());
}

void restart_task(void *arg)
{
    const char *reason = static_cast<const char *>(arg);
    vTaskDelay(pdMS_TO_TICKS(kRestartDelayMs));
    ESP_LOGI(kTag, "restarting P4: %s", reason != nullptr ? reason : "requested");
    esp_restart();
}

void schedule_restart(const char *reason)
{
    if (xTaskCreate(restart_task, "p4_restart", 2048, const_cast<char *>(reason), tskIDLE_PRIORITY + 1, nullptr) != pdPASS) {
        ESP_LOGE(kTag, "failed to schedule P4 restart");
    }
}

esp_err_t p4_restart_handler(httpd_req_t *req)
{
    if (require_api_auth(req, true) != ESP_OK) {
        return ESP_FAIL;
    }

    ESP_LOGI(kTag, "P4 restart requested from web UI");
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_set_hdr(req, "Connection", "close");
    httpd_resp_sendstr(req, "{\"ok\":true,\"restart\":true}");
    schedule_restart("web UI request");
    return ESP_OK;
}

esp_err_t h2_restart_handler(httpd_req_t *req)
{
    if (require_api_auth(req, true) != ESP_OK) {
        return ESP_FAIL;
    }

    const std::string transport = read_h2_link_transport();
    if (transport != kH2LinkTransportUartGpio) {
        ESP_LOGW(kTag, "H2 restart rejected: transport=%s", transport.c_str());
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "H2 restart requires uart_gpio transport");
        return ESP_FAIL;
    }

    if (!g_h2_uart.installed) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "H2 UART runtime is not active");
        return ESP_FAIL;
    }

    H2UartLockGuard lock;
    if (!lock.take(1000)) {
        httpd_resp_set_status(req, "503 Service Unavailable");
        httpd_resp_sendstr(req, "H2 UART is busy");
        return ESP_FAIL;
    }

    uart_flush_input(h2_uart_port());

    auto next_restart_sequence = []() {
        static uint16_t restart_sequence = 6000;
        const uint16_t sequence = restart_sequence++;
        if (restart_sequence < 6000) {
            restart_sequence = 6000;
        }
        return sequence;
    };

    const uint16_t probe_sequence = next_restart_sequence();
    const uint16_t restart_sequence = next_restart_sequence();

    H2RuntimeInfo status;
    esp_err_t err = h2_uart_autotune_query_info(probe_sequence,
                                                ZM_H2_UART_AUTOTUNE_PROBE_TIMEOUT_MS,
                                                &status);
    if (err != ESP_OK) {
        std::string message = status.message.empty() ? esp_err_to_name(err) : status.message;
        if (err == ESP_ERR_TIMEOUT && h2_uart_query_saw_local_echo(status.query)) {
            message = "P4 UART RX received its own restart probe; check H2 TX wiring";
        }
        httpd_resp_set_status(req, "504 Gateway Timeout");
        httpd_resp_sendstr(req, message.c_str());
        return ESP_FAIL;
    }

    H2OtaAck ack;
    err = h2_uart_send_restart(restart_sequence, 3000, &ack);
    if (err != ESP_OK) {
        const std::string message = ack.received && !ack.message.empty()
                                        ? ack.message
                                        : std::string("H2 restart command failed: ") + esp_err_to_name(err);
        if (ack.received) {
            httpd_resp_set_status(req, "409 Conflict");
            httpd_resp_sendstr(req, message.c_str());
        } else {
            httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, message.c_str());
        }
        return ESP_FAIL;
    }

    const std::string body = "{\"ok\":true,"
                             "\"restart\":true,"
                             "\"transport\":\"" + zigbee_mirror::json_escape(transport) + "\","
                             "\"sequence\":" + std::to_string(restart_sequence) + ","
                             "\"message\":\"" + zigbee_mirror::json_escape(ack.message.empty() ? "restarting H2" : ack.message) + "\"}";
    return send_json(req, body.c_str());
}

esp_err_t h2_firmware_upload_handler(httpd_req_t *req)
{
    if (require_api_auth(req, true) != ESP_OK) {
        return ESP_FAIL;
    }

    const std::string transport = read_h2_link_transport();
    if (transport != kH2LinkTransportUartGpio) {
        ESP_LOGW(kTag, "H2 firmware upload rejected: transport=%s", transport.c_str());
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "H2 firmware upload requires uart_gpio transport");
        return ESP_FAIL;
    }

    if (!g_h2_uart.installed) {
        ESP_LOGW(kTag, "H2 firmware upload rejected: UART runtime is not active");
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "H2 UART runtime is not active; restart P4 after selecting uart_gpio");
        return ESP_FAIL;
    }

    const size_t content_len = req->content_len;
    if (content_len == 0) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "empty firmware image");
        return ESP_FAIL;
    }

    if (content_len > ZM_H2_OTA_MAX_IMAGE_SIZE) {
        ESP_LOGE(kTag,
                 "H2 OTA image too large: %lu bytes, max %lu bytes",
                 static_cast<unsigned long>(content_len),
                 static_cast<unsigned long>(ZM_H2_OTA_MAX_IMAGE_SIZE));
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "H2 firmware image too large");
        return ESP_FAIL;
    }

    H2UartLockGuard lock;
    if (!lock.take(1000)) {
        httpd_resp_set_status(req, "503 Service Unavailable");
        httpd_resp_sendstr(req, "H2 UART is busy");
        return ESP_FAIL;
    }

    char *buffer = static_cast<char *>(std::malloc(zigbee_mirror::ota_protocol::kMaxChunkDataSize));
    if (buffer == nullptr) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "out of memory");
        return ESP_FAIL;
    }

    ESP_LOGI(kTag,
             "starting H2 UART OTA upload: %lu bytes, p4_uart_tx=GPIO%d p4_uart_rx=GPIO%d",
             static_cast<unsigned long>(content_len),
             ZM_H2_UART_TX_GPIO,
             ZM_H2_UART_RX_GPIO);

    uart_flush_input(h2_uart_port());

    uint16_t sequence = 1000;
    H2RuntimeInfo probe;
    esp_err_t err = h2_uart_autotune_query_info(sequence++,
                                                ZM_H2_UART_AUTOTUNE_PROBE_TIMEOUT_MS,
                                                &probe);
    if (err != ESP_OK) {
        const std::string message = "H2 OTA baud auto-tune failed: " + std::string(esp_err_to_name(err));
        std::free(buffer);
        ESP_LOGE(kTag, "%s", message.c_str());
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, message.c_str());
        return ESP_FAIL;
    }
    ESP_LOGI(kTag,
             "H2 UART OTA using baud=%d fw=%s version=%s",
             g_h2_uart.active_baud,
             probe.info.firmware_name.c_str(),
             probe.info.firmware_version.c_str());

    H2OtaAck ack;
    const uint8_t zero_sha[zigbee_mirror::ota_protocol::kSha256Size] = {};
    err = h2_uart_send_ota_command(sequence++,
                                   zigbee_mirror::ota_protocol::kCommandBegin,
                                   zigbee_mirror::ota_protocol::make_begin_payload(static_cast<uint32_t>(content_len), zero_sha),
                                   ZM_H2_OTA_ACK_TIMEOUT_MS,
                                   &ack);
    if (err != ESP_OK) {
        const std::string message = h2_ota_failure_message("H2 OTA begin", err, ack);
        std::free(buffer);
        ESP_LOGE(kTag, "%s", message.c_str());
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, message.c_str());
        return ESP_FAIL;
    }

    mbedtls_sha256_context sha;
    mbedtls_sha256_init(&sha);
    if (mbedtls_sha256_starts(&sha, 0) != 0) {
        h2_uart_send_ota_abort(sequence++);
        mbedtls_sha256_free(&sha);
        std::free(buffer);
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "SHA-256 init failed");
        return ESP_FAIL;
    }

    size_t remaining = content_len;
    uint32_t offset = 0;
    uint8_t timeout_count = 0;
    while (remaining > 0) {
        const size_t to_read = std::min(remaining, zigbee_mirror::ota_protocol::kMaxChunkDataSize);
        const int received = httpd_req_recv(req, buffer, to_read);
        if (received <= 0) {
            if (received == HTTPD_SOCK_ERR_TIMEOUT) {
                ++timeout_count;
                if (timeout_count < kHttpRecvTimeoutLimit) {
                    continue;
                }
            }

            h2_uart_send_ota_abort(sequence++);
            mbedtls_sha256_free(&sha);
            std::free(buffer);
            ESP_LOGE(kTag, "H2 OTA upload receive failed after %lu bytes", static_cast<unsigned long>(offset));
            httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "firmware upload failed");
            return ESP_FAIL;
        }

        timeout_count = 0;
        if (mbedtls_sha256_update(&sha,
                                  reinterpret_cast<const unsigned char *>(buffer),
                                  static_cast<size_t>(received)) != 0) {
            h2_uart_send_ota_abort(sequence++);
            mbedtls_sha256_free(&sha);
            std::free(buffer);
            httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "SHA-256 update failed");
            return ESP_FAIL;
        }

        ack = {};
        err = h2_uart_send_ota_command(sequence++,
                                       zigbee_mirror::ota_protocol::kCommandChunk,
                                       zigbee_mirror::ota_protocol::make_chunk_payload(offset,
                                                                                      reinterpret_cast<const uint8_t *>(buffer),
                                                                                      static_cast<size_t>(received)),
                                       ZM_H2_OTA_ACK_TIMEOUT_MS,
                                       &ack);
        const uint32_t next_offset = offset + static_cast<uint32_t>(received);
        if (err != ESP_OK || ack.offset != next_offset) {
            const std::string message = err != ESP_OK
                                            ? h2_ota_failure_message("H2 OTA chunk", err, ack)
                                            : "H2 OTA chunk failed: unexpected ack offset";
            h2_uart_send_ota_abort(sequence++);
            mbedtls_sha256_free(&sha);
            std::free(buffer);
            ESP_LOGE(kTag, "%s", message.c_str());
            httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, message.c_str());
            return ESP_FAIL;
        }

        offset = next_offset;
        remaining -= static_cast<size_t>(received);
    }

    std::array<uint8_t, zigbee_mirror::ota_protocol::kSha256Size> final_sha = {};
    if (mbedtls_sha256_finish(&sha, final_sha.data()) != 0) {
        h2_uart_send_ota_abort(sequence++);
        mbedtls_sha256_free(&sha);
        std::free(buffer);
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "SHA-256 finish failed");
        return ESP_FAIL;
    }
    mbedtls_sha256_free(&sha);
    std::free(buffer);

    ack = {};
    err = h2_uart_send_ota_command(sequence++,
                                   zigbee_mirror::ota_protocol::kCommandEnd,
                                   zigbee_mirror::ota_protocol::make_end_payload(static_cast<uint32_t>(content_len), final_sha.data()),
                                   ZM_H2_OTA_END_TIMEOUT_MS,
                                   &ack);
    if (err != ESP_OK || ack.offset != static_cast<uint32_t>(content_len)) {
        const std::string message = err != ESP_OK
                                        ? h2_ota_failure_message("H2 OTA end", err, ack)
                                        : "H2 OTA end failed: unexpected ack offset";
        h2_uart_send_ota_abort(sequence++);
        ESP_LOGE(kTag, "%s", message.c_str());
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, message.c_str());
        return ESP_FAIL;
    }

    ESP_LOGI(kTag, "H2 UART OTA upload complete: %lu bytes", static_cast<unsigned long>(content_len));

    std::string body = "{\"ok\":true,"
                       "\"transport\":\"" + zigbee_mirror::json_escape(transport) + "\","
                       "\"bytes\":" + std::to_string(content_len) + ","
                       "\"h2Restart\":true}";
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_set_hdr(req, "Connection", "close");
    return httpd_resp_send(req, body.c_str(), HTTPD_RESP_USE_STRLEN);
}

esp_err_t p4_ota_upload_handler(httpd_req_t *req)
{
    if (require_api_auth(req, true) != ESP_OK) {
        return ESP_FAIL;
    }

    const esp_partition_t *update_partition = esp_ota_get_next_update_partition(nullptr);
    if (update_partition == nullptr) {
        ESP_LOGE(kTag, "no OTA update partition available");
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "no OTA partition");
        return ESP_FAIL;
    }

    const size_t content_len = req->content_len;
    if (content_len == 0) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "empty firmware image");
        return ESP_FAIL;
    }

    if (content_len > update_partition->size) {
        ESP_LOGE(kTag,
                 "OTA image too large: %lu bytes, partition %s has %lu bytes",
                 static_cast<unsigned long>(content_len),
                 update_partition->label,
                 static_cast<unsigned long>(update_partition->size));
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "firmware image too large");
        return ESP_FAIL;
    }

    char *buffer = static_cast<char *>(std::malloc(kOtaChunkSize));
    if (buffer == nullptr) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "out of memory");
        return ESP_FAIL;
    }

    ESP_LOGI(kTag,
             "starting P4 OTA upload: %lu bytes -> partition %s @ 0x%lx",
             static_cast<unsigned long>(content_len),
             update_partition->label,
             static_cast<unsigned long>(update_partition->address));

    esp_ota_handle_t ota_handle = 0;
    esp_err_t err = esp_ota_begin(update_partition, content_len, &ota_handle);
    if (err != ESP_OK) {
        std::free(buffer);
        ESP_LOGE(kTag, "esp_ota_begin failed: %s", esp_err_to_name(err));
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, esp_err_to_name(err));
        return ESP_FAIL;
    }

    size_t remaining = content_len;
    size_t written = 0;
    uint8_t timeout_count = 0;
    while (remaining > 0) {
        const size_t to_read = remaining < kOtaChunkSize ? remaining : kOtaChunkSize;
        const int received = httpd_req_recv(req, buffer, to_read);
        if (received <= 0) {
            if (received == HTTPD_SOCK_ERR_TIMEOUT) {
                ++timeout_count;
                if (timeout_count < kHttpRecvTimeoutLimit) {
                    continue;
                }
            }

            esp_ota_abort(ota_handle);
            std::free(buffer);
            ESP_LOGE(kTag, "OTA upload receive failed after %lu bytes", static_cast<unsigned long>(written));
            httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "firmware upload failed");
            return ESP_FAIL;
        }

        timeout_count = 0;
        err = esp_ota_write(ota_handle, buffer, received);
        if (err != ESP_OK) {
            esp_ota_abort(ota_handle);
            std::free(buffer);
            ESP_LOGE(kTag, "esp_ota_write failed after %lu bytes: %s", static_cast<unsigned long>(written), esp_err_to_name(err));
            httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, esp_err_to_name(err));
            return ESP_FAIL;
        }

        written += static_cast<size_t>(received);
        remaining -= static_cast<size_t>(received);
    }

    std::free(buffer);

    err = esp_ota_end(ota_handle);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "esp_ota_end failed: %s", esp_err_to_name(err));
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, esp_err_to_name(err));
        return ESP_FAIL;
    }

    err = esp_ota_set_boot_partition(update_partition);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "esp_ota_set_boot_partition failed: %s", esp_err_to_name(err));
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, esp_err_to_name(err));
        return ESP_FAIL;
    }

    ESP_LOGI(kTag, "P4 OTA upload complete, boot partition set to %s", update_partition->label);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_set_hdr(req, "Connection", "close");
    httpd_resp_sendstr(req, "{\"ok\":true,\"restart\":true}");
    schedule_restart("OTA update");
    return ESP_OK;
}

extern const uint8_t update_manifest_public_key_pem_start[] asm("_binary_update_manifest_public_key_pem_start");
extern const uint8_t update_manifest_public_key_pem_end[] asm("_binary_update_manifest_public_key_pem_end");

struct OnlineUpdateRuntime {
    zigbee_mirror::UpdateChannel channel = zigbee_mirror::UpdateChannel::Stable;
    bool automatic_checks = true;
    bool busy = false;
    std::string operation = "idle";
    std::string phase = "idle";
    uint32_t progress = 0;
    uint64_t bytes_received = 0;
    uint64_t bytes_total = 0;
    uint32_t last_checked_uptime_ms = 0;
    std::string current_h2_version;
    std::string message;
    std::string error;
    bool has_manifest = false;
    bool p4_update_available = false;
    bool h2_update_available = false;
    zigbee_mirror::UpdateManifest manifest;
};

SemaphoreHandle_t g_online_update_lock = nullptr;
TaskHandle_t g_online_update_task = nullptr;
TaskHandle_t g_online_update_scheduler_task = nullptr;
OnlineUpdateRuntime g_online_update;

struct OnlineUpdateLockGuard {
    bool locked = false;

    OnlineUpdateLockGuard()
    {
        if (g_online_update_lock != nullptr) {
            locked = xSemaphoreTake(g_online_update_lock, pdMS_TO_TICKS(2000)) == pdTRUE;
        }
    }

    ~OnlineUpdateLockGuard()
    {
        if (locked) {
            xSemaphoreGive(g_online_update_lock);
        }
    }
};

OnlineUpdateRuntime online_update_snapshot()
{
    OnlineUpdateLockGuard lock;
    return lock.locked ? g_online_update : OnlineUpdateRuntime{};
}

void online_update_set_phase(const char *phase,
                             const std::string &message,
                             uint64_t received = 0,
                             uint64_t total = 0)
{
    OnlineUpdateLockGuard lock;
    if (!lock.locked) {
        return;
    }
    g_online_update.phase = phase == nullptr ? "unknown" : phase;
    g_online_update.message = message;
    g_online_update.error.clear();
    g_online_update.bytes_received = received;
    g_online_update.bytes_total = total;
    g_online_update.progress = total == 0
                                   ? 0
                                   : static_cast<uint32_t>(std::min<uint64_t>(100, (received * 100) / total));
}

void online_update_set_progress(uint64_t received, uint64_t total)
{
    OnlineUpdateLockGuard lock;
    if (!lock.locked) {
        return;
    }
    g_online_update.bytes_received = received;
    g_online_update.bytes_total = total;
    g_online_update.progress = total == 0
                                   ? 0
                                   : static_cast<uint32_t>(std::min<uint64_t>(100, (received * 100) / total));
}

void online_update_fail(const std::string &message)
{
    OnlineUpdateLockGuard lock;
    if (!lock.locked) {
        return;
    }
    g_online_update.busy = false;
    g_online_update.operation = "error";
    g_online_update.phase = "error";
    g_online_update.error = message;
    g_online_update.message.clear();
    mqtt_request_publish();
}

void online_update_complete(const std::string &message)
{
    OnlineUpdateLockGuard lock;
    if (!lock.locked) {
        return;
    }
    g_online_update.busy = false;
    g_online_update.operation = "complete";
    g_online_update.phase = "complete";
    g_online_update.progress = 100;
    g_online_update.message = message;
    g_online_update.error.clear();
    mqtt_request_publish();
}

esp_err_t save_online_update_settings(zigbee_mirror::UpdateChannel channel, bool automatic_checks)
{
    nvs_handle_t handle = 0;
    esp_err_t err = nvs_open(kUpdateNvsNamespace, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        return err;
    }
    err = nvs_set_str(handle, kUpdateChannelNvsKey, zigbee_mirror::update_channel_name(channel));
    if (err == ESP_OK) {
        err = nvs_set_u8(handle, kUpdateAutomaticNvsKey, automatic_checks ? 1 : 0);
    }
    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }
    nvs_close(handle);
    return err;
}

esp_err_t save_online_update_version(const char *key, const std::string &version)
{
    nvs_handle_t handle = 0;
    esp_err_t err = nvs_open(kUpdateNvsNamespace, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        return err;
    }
    err = version.empty() ? nvs_erase_key(handle, key) : nvs_set_str(handle, key, version.c_str());
    if (err == ESP_ERR_NVS_NOT_FOUND && version.empty()) {
        err = ESP_OK;
    }
    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }
    nvs_close(handle);
    return err;
}

bool base64_decode(const std::string &encoded, std::vector<uint8_t> *decoded)
{
    if (decoded == nullptr || encoded.empty()) {
        return false;
    }
    std::vector<uint8_t> output((encoded.size() * 3) / 4 + 4);
    size_t output_size = 0;
    const int result = mbedtls_base64_decode(output.data(),
                                             output.size(),
                                             &output_size,
                                             reinterpret_cast<const unsigned char *>(encoded.data()),
                                             encoded.size());
    if (result != 0) {
        return false;
    }
    output.resize(output_size);
    *decoded = std::move(output);
    return true;
}

bool verify_update_manifest_envelope(const std::string &envelope,
                                     zigbee_mirror::UpdateChannel expected_channel,
                                     zigbee_mirror::UpdateManifest *manifest,
                                     std::string *error)
{
    cJSON *root = cJSON_ParseWithLength(envelope.data(), envelope.size());
    if (root == nullptr || !cJSON_IsObject(root)) {
        if (root != nullptr) {
            cJSON_Delete(root);
        }
        set_error(error, "update manifest envelope is not valid JSON");
        return false;
    }

    const cJSON *version = cJSON_GetObjectItemCaseSensitive(root, "manifestVersion");
    const cJSON *algorithm = cJSON_GetObjectItemCaseSensitive(root, "algorithm");
    const cJSON *payload_value = cJSON_GetObjectItemCaseSensitive(root, "payload");
    const cJSON *signature_value = cJSON_GetObjectItemCaseSensitive(root, "signature");
    if (!cJSON_IsNumber(version) || version->valueint != 1 ||
        !cJSON_IsString(algorithm) || algorithm->valuestring == nullptr ||
        std::strcmp(algorithm->valuestring, "ECDSA-P256-SHA256") != 0 ||
        !cJSON_IsString(payload_value) || payload_value->valuestring == nullptr ||
        !cJSON_IsString(signature_value) || signature_value->valuestring == nullptr) {
        cJSON_Delete(root);
        set_error(error, "update manifest envelope has unsupported or missing fields");
        return false;
    }

    std::vector<uint8_t> payload;
    std::vector<uint8_t> signature;
    const bool decoded = base64_decode(payload_value->valuestring, &payload) &&
                         base64_decode(signature_value->valuestring, &signature);
    cJSON_Delete(root);
    if (!decoded || payload.empty() || signature.empty()) {
        set_error(error, "update manifest payload or signature is not valid base64");
        return false;
    }

    std::array<uint8_t, 32> digest = {};
    if (mbedtls_sha256(payload.data(), payload.size(), digest.data(), 0) != 0) {
        set_error(error, "failed to hash update manifest payload");
        return false;
    }

    mbedtls_pk_context public_key;
    mbedtls_pk_init(&public_key);
    const size_t key_size = static_cast<size_t>(update_manifest_public_key_pem_end -
                                                update_manifest_public_key_pem_start);
    int result = mbedtls_pk_parse_public_key(&public_key,
                                             update_manifest_public_key_pem_start,
                                             key_size);
    if (result == 0) {
        result = mbedtls_pk_verify(&public_key,
                                   MBEDTLS_MD_SHA256,
                                   digest.data(),
                                   digest.size(),
                                   signature.data(),
                                   signature.size());
    }
    mbedtls_pk_free(&public_key);
    if (result != 0) {
        set_error(error, "update manifest signature verification failed");
        return false;
    }

    const std::string payload_json(reinterpret_cast<const char *>(payload.data()), payload.size());
    return zigbee_mirror::parse_update_manifest_payload(payload_json,
                                                        expected_channel,
                                                        manifest,
                                                        error);
}

using UpdateDownloadSink = esp_err_t (*)(const uint8_t *data, size_t size, void *context);

struct UpdateHttpDownload {
    UpdateDownloadSink sink = nullptr;
    void *sink_context = nullptr;
    size_t received = 0;
    size_t max_size = 0;
    esp_err_t sink_error = ESP_OK;
};

esp_err_t update_http_event(esp_http_client_event_t *event)
{
    auto *download = static_cast<UpdateHttpDownload *>(event->user_data);
    if (download == nullptr || event->event_id != HTTP_EVENT_ON_DATA || event->data_len <= 0) {
        return ESP_OK;
    }
    const size_t size = static_cast<size_t>(event->data_len);
    if (download->received > download->max_size || size > download->max_size - download->received) {
        download->sink_error = ESP_ERR_NO_MEM;
        return ESP_FAIL;
    }
    if (download->sink != nullptr) {
        download->sink_error = download->sink(static_cast<const uint8_t *>(event->data),
                                              size,
                                              download->sink_context);
        if (download->sink_error != ESP_OK) {
            return download->sink_error;
        }
    }
    download->received += size;
    return ESP_OK;
}

esp_err_t download_https(const std::string &url,
                         size_t max_size,
                         UpdateDownloadSink sink,
                         void *sink_context,
                         size_t *received,
                         std::string *error)
{
    if (url.rfind("https://", 0) != 0) {
        set_error(error, "update URL must use HTTPS");
        return ESP_ERR_INVALID_ARG;
    }

    UpdateHttpDownload download;
    download.sink = sink;
    download.sink_context = sink_context;
    download.max_size = max_size;

    esp_http_client_config_t config = {};
    config.url = url.c_str();
    config.event_handler = update_http_event;
    config.user_data = &download;
    config.timeout_ms = kUpdateHttpTimeoutMs;
    config.buffer_size = kOtaChunkSize;
    config.buffer_size_tx = 1024;
    config.max_redirection_count = 8;
    config.crt_bundle_attach = esp_crt_bundle_attach;

    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (client == nullptr) {
        set_error(error, "failed to create HTTPS update client");
        return ESP_ERR_NO_MEM;
    }
    esp_http_client_set_header(client, "Accept", "application/octet-stream, application/json");
    esp_http_client_set_header(client, "User-Agent", "zigbee-mirror-p4/" ZM_FIRMWARE_VERSION);
    const esp_err_t perform_err = esp_http_client_perform(client);
    const int status = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);

    if (received != nullptr) {
        *received = download.received;
    }
    if (download.sink_error != ESP_OK) {
        set_error(error, download.sink_error == ESP_ERR_NO_MEM
                             ? "download exceeds the expected maximum size"
                             : std::string("update stream failed: ") + esp_err_to_name(download.sink_error));
        return download.sink_error;
    }
    if (perform_err != ESP_OK) {
        set_error(error, std::string("HTTPS download failed: ") + esp_err_to_name(perform_err));
        return perform_err;
    }
    if (status < 200 || status >= 300) {
        set_error(error, "update server returned HTTP " + std::to_string(status));
        return ESP_ERR_HTTP_BASE;
    }
    return ESP_OK;
}

esp_err_t vector_download_sink(const uint8_t *data, size_t size, void *context)
{
    auto *output = static_cast<std::vector<uint8_t> *>(context);
    output->insert(output->end(), data, data + size);
    return ESP_OK;
}

struct VerifiedArtifactDownload {
    const zigbee_mirror::UpdateArtifact *artifact = nullptr;
    UpdateDownloadSink target_sink = nullptr;
    void *target_context = nullptr;
    mbedtls_sha256_context sha = {};
    size_t received = 0;
};

esp_err_t verified_artifact_sink(const uint8_t *data, size_t size, void *context)
{
    auto *download = static_cast<VerifiedArtifactDownload *>(context);
    if (mbedtls_sha256_update(&download->sha, data, size) != 0) {
        return ESP_FAIL;
    }
    if (download->target_sink != nullptr) {
        const esp_err_t err = download->target_sink(data, size, download->target_context);
        if (err != ESP_OK) {
            return err;
        }
    }
    download->received += size;
    online_update_set_progress(download->received, download->artifact->size);
    return ESP_OK;
}

esp_err_t download_verified_artifact(const zigbee_mirror::UpdateArtifact &artifact,
                                     UpdateDownloadSink sink,
                                     void *sink_context,
                                     std::string *error)
{
    VerifiedArtifactDownload download;
    download.artifact = &artifact;
    download.target_sink = sink;
    download.target_context = sink_context;
    mbedtls_sha256_init(&download.sha);
    if (mbedtls_sha256_starts(&download.sha, 0) != 0) {
        mbedtls_sha256_free(&download.sha);
        set_error(error, "failed to initialize artifact SHA-256");
        return ESP_FAIL;
    }

    size_t received = 0;
    esp_err_t err = download_https(artifact.url,
                                   artifact.size,
                                   verified_artifact_sink,
                                   &download,
                                   &received,
                                   error);
    std::array<uint8_t, 32> digest = {};
    if (err == ESP_OK && mbedtls_sha256_finish(&download.sha, digest.data()) != 0) {
        err = ESP_FAIL;
        set_error(error, "failed to finalize artifact SHA-256");
    }
    mbedtls_sha256_free(&download.sha);
    if (err != ESP_OK) {
        return err;
    }
    if (received != artifact.size) {
        set_error(error, "downloaded artifact size does not match the signed manifest");
        return ESP_ERR_INVALID_SIZE;
    }
    const std::string actual_sha = bytes_to_hex_exact(digest.data(), digest.size());
    if (actual_sha != artifact.sha256) {
        set_error(error, "downloaded artifact SHA-256 does not match the signed manifest");
        return ESP_ERR_INVALID_CRC;
    }
    return ESP_OK;
}

struct H2OnlineOtaContext {
    uint16_t sequence = 20000;
    uint32_t offset = 0;
    std::string error;
};

esp_err_t h2_online_ota_sink(const uint8_t *data, size_t size, void *context)
{
    auto *ota = static_cast<H2OnlineOtaContext *>(context);
    size_t consumed = 0;
    while (consumed < size) {
        const size_t chunk_size = std::min(size - consumed, zigbee_mirror::ota_protocol::kMaxChunkDataSize);
        H2OtaAck ack;
        const esp_err_t err = h2_uart_send_ota_command(
            ota->sequence++,
            zigbee_mirror::ota_protocol::kCommandChunk,
            zigbee_mirror::ota_protocol::make_chunk_payload(ota->offset, data + consumed, chunk_size),
            ZM_H2_OTA_ACK_TIMEOUT_MS,
            &ack);
        const uint32_t next_offset = ota->offset + static_cast<uint32_t>(chunk_size);
        if (err != ESP_OK || ack.offset != next_offset) {
            ota->error = err != ESP_OK
                             ? h2_ota_failure_message("H2 online OTA chunk", err, ack)
                             : "H2 online OTA chunk returned an unexpected offset";
            return err != ESP_OK ? err : ESP_ERR_INVALID_RESPONSE;
        }
        ota->offset = next_offset;
        consumed += chunk_size;
    }
    return ESP_OK;
}

esp_err_t install_h2_online_artifact(const zigbee_mirror::UpdateArtifact &artifact, std::string *error)
{
    if (read_h2_link_transport() != kH2LinkTransportUartGpio || !g_h2_uart.installed) {
        set_error(error, "H2 online update requires the active Wiring / UART transport");
        return ESP_ERR_INVALID_STATE;
    }
    if (artifact.size > ZM_H2_OTA_MAX_IMAGE_SIZE) {
        set_error(error, "signed H2 artifact is larger than the H2 OTA limit");
        return ESP_ERR_INVALID_SIZE;
    }

    std::vector<uint8_t> expected_sha;
    if (!hex_to_bytes(artifact.sha256, &expected_sha) || expected_sha.size() != 32) {
        set_error(error, "signed H2 artifact hash is invalid");
        return ESP_ERR_INVALID_ARG;
    }

    H2UartLockGuard lock;
    if (!lock.take(5000)) {
        set_error(error, "H2 UART is busy");
        return ESP_ERR_TIMEOUT;
    }
    uart_flush_input(h2_uart_port());

    H2OnlineOtaContext ota;
    H2RuntimeInfo current;
    esp_err_t err = h2_uart_autotune_query_info(ota.sequence++, ZM_H2_UART_AUTOTUNE_PROBE_TIMEOUT_MS, &current);
    if (err != ESP_OK) {
        set_error(error, "H2 did not respond before online update");
        return err;
    }

    H2OtaAck ack;
    err = h2_uart_send_ota_command(
        ota.sequence++,
        zigbee_mirror::ota_protocol::kCommandBegin,
        zigbee_mirror::ota_protocol::make_begin_payload(static_cast<uint32_t>(artifact.size), expected_sha.data()),
        ZM_H2_OTA_ACK_TIMEOUT_MS,
        &ack);
    if (err != ESP_OK) {
        set_error(error, h2_ota_failure_message("H2 online OTA begin", err, ack));
        return err;
    }

    err = download_verified_artifact(artifact, h2_online_ota_sink, &ota, error);
    if (err != ESP_OK) {
        h2_uart_send_ota_abort(ota.sequence++);
        if (error != nullptr && error->empty() && !ota.error.empty()) {
            *error = ota.error;
        }
        return err;
    }

    ack = {};
    err = h2_uart_send_ota_command(
        ota.sequence++,
        zigbee_mirror::ota_protocol::kCommandEnd,
        zigbee_mirror::ota_protocol::make_end_payload(static_cast<uint32_t>(artifact.size), expected_sha.data()),
        ZM_H2_OTA_END_TIMEOUT_MS,
        &ack);
    if (err != ESP_OK || ack.offset != artifact.size) {
        set_error(error, err != ESP_OK
                             ? h2_ota_failure_message("H2 online OTA end", err, ack)
                             : "H2 online OTA end returned an unexpected offset");
        return err != ESP_OK ? err : ESP_ERR_INVALID_RESPONSE;
    }

    online_update_set_phase("waiting_h2", "Waiting for H2 to restart and confirm its version");
    vTaskDelay(pdMS_TO_TICKS(1500));
    const int64_t validation_started_us = esp_timer_get_time();
    bool target_version_seen = false;
    for (int attempt = 0; attempt < 12; ++attempt) {
        uart_flush_input(h2_uart_port());
        H2RuntimeInfo refreshed;
        err = h2_uart_query_info(ota.sequence++, 1500, &refreshed);
        if (err == ESP_OK && refreshed.info.firmware_version == artifact.version) {
            target_version_seen = true;
            if (esp_timer_get_time() - validation_started_us >= 9000000LL) {
                return ESP_OK;
            }
        }
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
    set_error(error, target_version_seen
                         ? "H2 target version did not remain healthy through the validation window"
                         : "H2 restarted but did not confirm the target firmware version");
    return ESP_ERR_INVALID_RESPONSE;
}

struct P4OnlineOtaContext {
    esp_ota_handle_t handle = 0;
};

esp_err_t p4_online_ota_sink(const uint8_t *data, size_t size, void *context)
{
    auto *ota = static_cast<P4OnlineOtaContext *>(context);
    return esp_ota_write(ota->handle, data, size);
}

esp_err_t install_p4_online_artifact(const zigbee_mirror::UpdateArtifact &artifact, std::string *error)
{
    const esp_partition_t *partition = esp_ota_get_next_update_partition(nullptr);
    if (partition == nullptr || artifact.size > partition->size) {
        set_error(error, "P4 OTA partition is unavailable or too small");
        return ESP_ERR_INVALID_SIZE;
    }

    P4OnlineOtaContext ota;
    esp_err_t err = esp_ota_begin(partition, artifact.size, &ota.handle);
    if (err != ESP_OK) {
        set_error(error, std::string("P4 OTA begin failed: ") + esp_err_to_name(err));
        return err;
    }
    err = download_verified_artifact(artifact, p4_online_ota_sink, &ota, error);
    if (err != ESP_OK) {
        esp_ota_abort(ota.handle);
        return err;
    }
    err = esp_ota_end(ota.handle);
    if (err != ESP_OK) {
        set_error(error, std::string("P4 image validation failed: ") + esp_err_to_name(err));
        return err;
    }
    err = save_online_update_version(kUpdatePendingVersionNvsKey, artifact.version);
    if (err == ESP_OK) {
        err = esp_ota_set_boot_partition(partition);
    }
    if (err != ESP_OK) {
        save_online_update_version(kUpdatePendingVersionNvsKey, {});
        set_error(error, std::string("P4 boot partition update failed: ") + esp_err_to_name(err));
        return err;
    }
    return ESP_OK;
}

std::string query_current_h2_version(uint32_t lock_timeout_ms)
{
    if (read_h2_link_transport() != kH2LinkTransportUartGpio || !g_h2_uart.installed) {
        return {};
    }
    H2UartLockGuard lock;
    if (!lock.take(lock_timeout_ms)) {
        return {};
    }
    H2RuntimeInfo info;
    static uint16_t sequence = 30000;
    const esp_err_t err = h2_uart_autotune_query_info(sequence++, ZM_H2_UART_AUTOTUNE_PROBE_TIMEOUT_MS, &info);
    return err == ESP_OK ? info.info.firmware_version : std::string();
}

bool artifact_update_available(const zigbee_mirror::UpdateArtifact &artifact, const std::string &current)
{
    return current.empty() ||
           (artifact.version != current &&
            zigbee_mirror::compare_firmware_versions(artifact.version, current) >= 0);
}

bool check_online_updates(std::string *error)
{
    const OnlineUpdateRuntime settings = online_update_snapshot();
    const char *manifest_url = settings.channel == zigbee_mirror::UpdateChannel::Beta
                                   ? kUpdateBetaManifestUrl
                                   : kUpdateStableManifestUrl;
    online_update_set_phase("checking", "Downloading and verifying the update manifest");

    std::vector<uint8_t> manifest_bytes;
    size_t received = 0;
    const esp_err_t err = download_https(manifest_url,
                                         kUpdateManifestMaxBytes,
                                         vector_download_sink,
                                         &manifest_bytes,
                                         &received,
                                         error);
    if (err != ESP_OK) {
        return false;
    }

    zigbee_mirror::UpdateManifest manifest;
    const std::string envelope(reinterpret_cast<const char *>(manifest_bytes.data()), manifest_bytes.size());
    if (!verify_update_manifest_envelope(envelope, settings.channel, &manifest, error)) {
        return false;
    }

    const std::string p4_version = esp_app_get_description()->version;
    const std::string h2_version = query_current_h2_version(1000);
    OnlineUpdateLockGuard lock;
    if (!lock.locked) {
        set_error(error, "update state lock is unavailable");
        return false;
    }
    g_online_update.has_manifest = true;
    g_online_update.manifest = std::move(manifest);
    g_online_update.current_h2_version = h2_version;
    g_online_update.p4_update_available = artifact_update_available(g_online_update.manifest.p4, p4_version);
    g_online_update.h2_update_available = artifact_update_available(g_online_update.manifest.h2, h2_version);
    g_online_update.last_checked_uptime_ms = p4_uptime_ms();
    g_online_update.bytes_received = received;
    g_online_update.bytes_total = received;
    g_online_update.progress = 100;
    g_online_update.message = (g_online_update.p4_update_available || g_online_update.h2_update_available)
                                  ? "A signed firmware update is available"
                                  : "P4 and H2 are up to date";
    g_online_update.error.clear();
    mqtt_request_publish();
    return true;
}

bool install_online_update(bool force, std::string *error)
{
    OnlineUpdateRuntime state = online_update_snapshot();
    if (!state.has_manifest) {
        if (!check_online_updates(error)) {
            return false;
        }
        state = online_update_snapshot();
    }

    const std::string current_p4 = esp_app_get_description()->version;
    const std::string current_h2 = query_current_h2_version(5000);
    if (!force && zigbee_mirror::compare_firmware_versions(state.manifest.p4.version, current_p4) < 0) {
        set_error(error,
                  "signed P4 version " + state.manifest.p4.version +
                      " is older than current P4 version " + current_p4);
        return false;
    }
    if (!force && !current_h2.empty() &&
        zigbee_mirror::compare_firmware_versions(state.manifest.h2.version, current_h2) < 0) {
        set_error(error,
                  "signed H2 version " + state.manifest.h2.version +
                      " is older than current H2 version " + current_h2);
        return false;
    }

    const bool update_h2 = force || current_h2 != state.manifest.h2.version;
    const bool update_p4 = force || current_p4 != state.manifest.p4.version;
    if (update_h2) {
        online_update_set_phase("installing_h2", "Downloading and installing H2 firmware", 0, state.manifest.h2.size);
        if (install_h2_online_artifact(state.manifest.h2, error) != ESP_OK) {
            return false;
        }
        OnlineUpdateLockGuard lock;
        if (lock.locked) {
            g_online_update.current_h2_version = state.manifest.h2.version;
            g_online_update.h2_update_available = false;
        }
    }

    if (update_p4) {
        online_update_set_phase("installing_p4", "Downloading and installing P4 firmware", 0, state.manifest.p4.size);
        if (install_p4_online_artifact(state.manifest.p4, error) != ESP_OK) {
            return false;
        }
        OnlineUpdateLockGuard lock;
        if (lock.locked) {
            g_online_update.operation = "restarting";
            g_online_update.phase = "restarting_p4";
            g_online_update.progress = 100;
            g_online_update.message = "P4 update installed; restarting into the new firmware";
            g_online_update.error.clear();
        }
        schedule_restart("signed online update");
        return true;
    }

    online_update_complete(update_h2 ? "H2 firmware update completed" : "P4 and H2 are already up to date");
    return true;
}

enum class OnlineUpdateTaskAction : uintptr_t {
    Check = 1,
    Install = 2,
    ForceInstall = 3,
};

void online_update_operation_task(void *arg)
{
    const auto action = static_cast<OnlineUpdateTaskAction>(reinterpret_cast<uintptr_t>(arg));
    const bool install = action != OnlineUpdateTaskAction::Check;
    std::string error;
    const bool ok = install
                        ? install_online_update(action == OnlineUpdateTaskAction::ForceInstall, &error)
                        : check_online_updates(&error);
    if (!ok) {
        ESP_LOGE(kTag, "online update %s failed: %s",
                 install ? "install" : "check",
                 error.c_str());
        online_update_fail(error.empty() ? "online update failed" : error);
    } else if (action == OnlineUpdateTaskAction::Check) {
        OnlineUpdateLockGuard lock;
        if (lock.locked) {
            g_online_update.busy = false;
            g_online_update.operation = "idle";
            g_online_update.phase = "idle";
        }
    }
    g_online_update_task = nullptr;
    vTaskDelete(nullptr);
}

bool start_online_update_operation(OnlineUpdateTaskAction action, std::string *error)
{
    {
        OnlineUpdateLockGuard lock;
        if (!lock.locked) {
            set_error(error, "update state lock is unavailable");
            return false;
        }
        if (g_online_update.busy || g_online_update_task != nullptr) {
            set_error(error, "another firmware update operation is already running");
            return false;
        }
        g_online_update.busy = true;
        if (action == OnlineUpdateTaskAction::Check) {
            g_online_update.operation = "check";
        } else if (action == OnlineUpdateTaskAction::ForceInstall) {
            g_online_update.operation = "force_install";
        } else {
            g_online_update.operation = "install";
        }
        g_online_update.phase = action == OnlineUpdateTaskAction::Check ? "checking" : "preparing";
        g_online_update.progress = 0;
        g_online_update.bytes_received = 0;
        g_online_update.bytes_total = 0;
        g_online_update.message.clear();
        g_online_update.error.clear();
    }
    if (xTaskCreate(online_update_operation_task,
                    "online_update",
                    kUpdateTaskStackSize,
                    reinterpret_cast<void *>(static_cast<uintptr_t>(action)),
                    tskIDLE_PRIORITY + 2,
                    &g_online_update_task) != pdPASS) {
        online_update_fail("failed to start the firmware update task");
        set_error(error, "failed to start the firmware update task");
        return false;
    }
    return true;
}

std::string online_update_status_json()
{
    const OnlineUpdateRuntime state = online_update_snapshot();
    const std::string p4_version = esp_app_get_description()->version;
    std::string body = "{\"ok\":true,\"channel\":\"";
    body += zigbee_mirror::update_channel_name(state.channel);
    body += "\",\"automaticChecks\":";
    body += json_bool(state.automatic_checks);
    const bool install_supported = read_h2_link_transport() == kH2LinkTransportUartGpio && g_h2_uart.installed;
    body += ",\"installSupported\":";
    body += json_bool(install_supported);
    body += ",\"installBlocker\":";
    body += install_supported ? "null" : "\"Online installation requires the active Wiring / UART H2 transport\"";
    body += ",\"busy\":";
    body += json_bool(state.busy);
    body += ",\"operation\":\"" + zigbee_mirror::json_escape(state.operation) + "\"";
    body += ",\"phase\":\"" + zigbee_mirror::json_escape(state.phase) + "\"";
    body += ",\"progress\":" + std::to_string(state.progress);
    body += ",\"bytesReceived\":" + std::to_string(state.bytes_received);
    body += ",\"bytesTotal\":" + std::to_string(state.bytes_total);
    body += ",\"lastCheckedUptimeMs\":" + std::to_string(state.last_checked_uptime_ms);
    body += ",\"message\":" + json_string_or_null(state.message);
    body += ",\"error\":" + json_string_or_null(state.error);
    body += ",\"current\":{\"p4\":\"" + zigbee_mirror::json_escape(p4_version) + "\",\"h2\":";
    body += json_string_or_null(state.current_h2_version);
    body += "},\"available\":";
    if (!state.has_manifest) {
        body += "null";
    } else {
        body += "{\"bundleVersion\":\"" + zigbee_mirror::json_escape(state.manifest.bundle_version) + "\"";
        body += ",\"commit\":\"" + zigbee_mirror::json_escape(state.manifest.commit) + "\"";
        body += ",\"publishedAt\":\"" + zigbee_mirror::json_escape(state.manifest.published_at) + "\"";
        body += ",\"releaseNotes\":\"" + zigbee_mirror::json_escape(state.manifest.release_notes) + "\"";
        body += ",\"p4\":{\"version\":\"" + zigbee_mirror::json_escape(state.manifest.p4.version) + "\",\"size\":" + std::to_string(state.manifest.p4.size) + ",\"updateAvailable\":" + json_bool(state.p4_update_available) + "}";
        body += ",\"h2\":{\"version\":\"" + zigbee_mirror::json_escape(state.manifest.h2.version) + "\",\"size\":" + std::to_string(state.manifest.h2.size) + ",\"updateAvailable\":" + json_bool(state.h2_update_available) + "}}";
    }
    body += "}";
    return body;
}

esp_err_t online_update_handler(httpd_req_t *req)
{
    if (require_api_auth(req, req->method != HTTP_GET) != ESP_OK) {
        return ESP_FAIL;
    }
    if (req->method == HTTP_GET) {
        const std::string body = online_update_status_json();
        return send_json(req, body.c_str());
    }

    std::string request_body;
    if (read_request_body(req, kSmallJsonBodyLimit, &request_body) != ESP_OK) {
        return ESP_FAIL;
    }
    cJSON *root = cJSON_ParseWithLength(request_body.data(), request_body.size());
    if (root == nullptr || !cJSON_IsObject(root)) {
        if (root != nullptr) {
            cJSON_Delete(root);
        }
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "invalid update request JSON");
        return ESP_FAIL;
    }

    if (req->method == HTTP_PUT) {
        const cJSON *channel_value = cJSON_GetObjectItemCaseSensitive(root, "channel");
        const cJSON *automatic_value = cJSON_GetObjectItemCaseSensitive(root, "automaticChecks");
        zigbee_mirror::UpdateChannel channel;
        if (!cJSON_IsString(channel_value) || channel_value->valuestring == nullptr ||
            !zigbee_mirror::parse_update_channel(channel_value->valuestring, &channel) ||
            !cJSON_IsBool(automatic_value)) {
            cJSON_Delete(root);
            httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "channel and automaticChecks are required");
            return ESP_FAIL;
        }
        const bool automatic_checks = cJSON_IsTrue(automatic_value);
        cJSON_Delete(root);
        const esp_err_t err = save_online_update_settings(channel, automatic_checks);
        if (err != ESP_OK) {
            httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, esp_err_to_name(err));
            return ESP_FAIL;
        }
        {
            OnlineUpdateLockGuard lock;
            if (lock.locked) {
                const bool channel_changed = g_online_update.channel != channel;
                g_online_update.channel = channel;
                g_online_update.automatic_checks = automatic_checks;
                if (channel_changed) {
                    g_online_update.has_manifest = false;
                    g_online_update.p4_update_available = false;
                    g_online_update.h2_update_available = false;
                    g_online_update.last_checked_uptime_ms = 0;
                }
            }
        }
        const std::string response = online_update_status_json();
        return send_json(req, response.c_str());
    }

    if (req->method == HTTP_POST) {
        const cJSON *action_value = cJSON_GetObjectItemCaseSensitive(root, "action");
        const cJSON *force_value = cJSON_GetObjectItemCaseSensitive(root, "force");
        const std::string action = cJSON_IsString(action_value) && action_value->valuestring != nullptr
                                       ? action_value->valuestring
                                       : "";
        const bool force_present = force_value != nullptr;
        const bool force = cJSON_IsTrue(force_value);
        const bool force_valid = !force_present || cJSON_IsBool(force_value);
        cJSON_Delete(root);
        if (!force_valid || (force_present && action != "install")) {
            httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "force must be a boolean used only with install");
            return ESP_FAIL;
        }
        OnlineUpdateTaskAction task_action;
        if (action == "check") {
            task_action = OnlineUpdateTaskAction::Check;
        } else if (action == "install") {
            task_action = force ? OnlineUpdateTaskAction::ForceInstall : OnlineUpdateTaskAction::Install;
        } else {
            httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "action must be check or install");
            return ESP_FAIL;
        }
        std::string error;
        if (!start_online_update_operation(task_action, &error)) {
            httpd_resp_set_status(req, "409 Conflict");
            return httpd_resp_sendstr(req, error.c_str());
        }
        httpd_resp_set_status(req, "202 Accepted");
        return send_json(req, online_update_status_json().c_str());
    }

    cJSON_Delete(root);
    httpd_resp_set_status(req, "405 Method Not Allowed");
    return httpd_resp_sendstr(req, "method not allowed");
}

void online_update_scheduler_task(void *arg)
{
    (void)arg;
    vTaskDelay(pdMS_TO_TICKS(kUpdateInitialCheckDelayMs));
    while (true) {
        const OnlineUpdateRuntime state = online_update_snapshot();
        if (state.automatic_checks && wait_for_ethernet_ipv4_ready("update checker", kHaStateNetworkReadyWaitMs)) {
            std::string error;
            start_online_update_operation(OnlineUpdateTaskAction::Check, &error);
        }
        vTaskDelay(pdMS_TO_TICKS(kUpdateAutomaticCheckIntervalMs));
    }
}

void initialise_online_update_runtime()
{
    if (g_online_update_lock == nullptr) {
        g_online_update_lock = xSemaphoreCreateMutex();
    }
    const std::string channel_value = read_nvs_string(kUpdateNvsNamespace,
                                                      kUpdateChannelNvsKey,
                                                      "stable");
    zigbee_mirror::UpdateChannel channel = zigbee_mirror::UpdateChannel::Stable;
    zigbee_mirror::parse_update_channel(channel_value, &channel);

    nvs_handle_t handle = 0;
    uint8_t automatic = 1;
    if (nvs_open(kUpdateNvsNamespace, NVS_READONLY, &handle) == ESP_OK) {
        nvs_get_u8(handle, kUpdateAutomaticNvsKey, &automatic);
        nvs_close(handle);
    }
    OnlineUpdateLockGuard lock;
    if (lock.locked) {
        g_online_update.channel = channel;
        g_online_update.automatic_checks = automatic != 0;
    }
}

void start_online_update_scheduler()
{
    if (g_online_update_scheduler_task != nullptr) {
        return;
    }
    if (xTaskCreate(online_update_scheduler_task,
                    "update_check",
                    kUpdateSchedulerTaskStackSize,
                    nullptr,
                    tskIDLE_PRIORITY + 1,
                    &g_online_update_scheduler_task) != pdPASS) {
        ESP_LOGE(kTag, "failed to start automatic update checker");
    }
}

std::string mqtt_device_mac_id()
{
    std::array<uint8_t, 6> mac = g_eth.mac_address;
    if (!g_eth.mac_configured) {
        if (esp_read_mac(mac.data(), ESP_MAC_ETH) != ESP_OK) {
            esp_efuse_mac_get_default(mac.data());
        }
    }
    char value[13] = {};
    std::snprintf(value,
                  sizeof(value),
                  "%02x%02x%02x%02x%02x%02x",
                  mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    return value;
}

std::string mqtt_effective_base_topic(const MqttConfig &config)
{
    return config.base_topic.empty()
               ? "zigbee-mirror/" + mqtt_device_mac_id()
               : config.base_topic;
}

MqttRuntimeSnapshot mqtt_runtime_snapshot()
{
    MqttRuntimeSnapshot snapshot;
    if (g_mqtt.lock != nullptr && xSemaphoreTake(g_mqtt.lock, pdMS_TO_TICKS(100)) == pdTRUE) {
        snapshot.connected = g_mqtt.connected;
        snapshot.state = g_mqtt.state;
        snapshot.last_error = g_mqtt.last_error;
        snapshot.reconnect_count = g_mqtt.reconnect_count;
        snapshot.publish_count = g_mqtt.publish_count;
        snapshot.connected_at_us = g_mqtt.connected_at_us;
        snapshot.last_publish_at_us = g_mqtt.last_publish_at_us;
        xSemaphoreGive(g_mqtt.lock);
    }
    return snapshot;
}

void mqtt_set_runtime_state(const std::string &state,
                            bool connected,
                            const std::string &error = {})
{
    if (g_mqtt.lock == nullptr || xSemaphoreTake(g_mqtt.lock, pdMS_TO_TICKS(100)) != pdTRUE) {
        return;
    }
    const bool was_connected = g_mqtt.connected;
    g_mqtt.connected = connected;
    g_mqtt.state = state;
    g_mqtt.last_error = error;
    if (connected && !was_connected) {
        g_mqtt.connected_at_us = esp_timer_get_time();
    } else if (!connected) {
        g_mqtt.connected_at_us = 0;
    }
    xSemaphoreGive(g_mqtt.lock);
}

void mqtt_record_publish()
{
    if (g_mqtt.lock != nullptr && xSemaphoreTake(g_mqtt.lock, pdMS_TO_TICKS(100)) == pdTRUE) {
        ++g_mqtt.publish_count;
        g_mqtt.last_publish_at_us = esp_timer_get_time();
        xSemaphoreGive(g_mqtt.lock);
    }
}

void mqtt_request_publish()
{
    TaskHandle_t task = nullptr;
    if (g_mqtt.lock != nullptr && xSemaphoreTake(g_mqtt.lock, 0) == pdTRUE) {
        g_mqtt.publish_requested = true;
        task = g_mqtt.manager_task;
        xSemaphoreGive(g_mqtt.lock);
    }
    if (task != nullptr) {
        xTaskNotifyGive(task);
    }
}

void mqtt_request_discovery()
{
    TaskHandle_t task = nullptr;
    if (g_mqtt.lock != nullptr && xSemaphoreTake(g_mqtt.lock, pdMS_TO_TICKS(100)) == pdTRUE) {
        g_mqtt.discovery_requested = true;
        g_mqtt.publish_requested = true;
        task = g_mqtt.manager_task;
        xSemaphoreGive(g_mqtt.lock);
    }
    if (task != nullptr) {
        xTaskNotifyGive(task);
    }
}

void mqtt_request_restart(const MqttConfig &config)
{
    TaskHandle_t task = nullptr;
    if (g_mqtt.lock != nullptr && xSemaphoreTake(g_mqtt.lock, pdMS_TO_TICKS(100)) == pdTRUE) {
        g_mqtt.restart_requested = true;
        g_mqtt.publish_requested = true;
        g_mqtt.discovery_requested = true;
        g_mqtt.state = config.enabled ? "restarting" : "disabling";
        g_mqtt.last_error.clear();
        task = g_mqtt.manager_task;
        xSemaphoreGive(g_mqtt.lock);
    }
    if (task != nullptr) {
        xTaskNotifyGive(task);
    }
}

bool mqtt_take_request_flags(bool *restart, bool *publish, bool *discovery)
{
    if (restart != nullptr) *restart = false;
    if (publish != nullptr) *publish = false;
    if (discovery != nullptr) *discovery = false;
    if (g_mqtt.lock == nullptr || xSemaphoreTake(g_mqtt.lock, pdMS_TO_TICKS(100)) != pdTRUE) {
        return false;
    }
    if (restart != nullptr) *restart = g_mqtt.restart_requested;
    if (publish != nullptr) *publish = g_mqtt.publish_requested;
    if (discovery != nullptr) *discovery = g_mqtt.discovery_requested;
    g_mqtt.restart_requested = false;
    g_mqtt.publish_requested = false;
    g_mqtt.discovery_requested = false;
    xSemaphoreGive(g_mqtt.lock);
    return true;
}

void mqtt_note_reconnect()
{
    if (g_mqtt.lock != nullptr && xSemaphoreTake(g_mqtt.lock, pdMS_TO_TICKS(100)) == pdTRUE) {
        ++g_mqtt.reconnect_count;
        xSemaphoreGive(g_mqtt.lock);
    }
}

void mqtt_event_handler(void *handler_args,
                        esp_event_base_t base,
                        int32_t event_id,
                        void *event_data)
{
    (void)handler_args;
    (void)base;
    auto *event = static_cast<esp_mqtt_event_handle_t>(event_data);
    if (event == nullptr) {
        return;
    }

    switch (event_id) {
    case MQTT_EVENT_CONNECTED:
        mqtt_set_runtime_state("connected", true);
        mqtt_note_reconnect();
        esp_mqtt_client_subscribe(event->client, g_mqtt_client_storage.birth_topic.c_str(), 1);
        mqtt_request_discovery();
        ESP_LOGI(kTag, "MQTT connected to %s:%u", g_mqtt_client_storage.config.host.c_str(),
                 static_cast<unsigned>(g_mqtt_client_storage.config.port));
        break;
    case MQTT_EVENT_DISCONNECTED:
        {
            const MqttRuntimeSnapshot runtime = mqtt_runtime_snapshot();
            mqtt_set_runtime_state("disconnected",
                                   false,
                                   runtime.last_error.empty() ? "broker connection lost" : runtime.last_error);
        }
        ESP_LOGW(kTag, "MQTT disconnected");
        break;
    case MQTT_EVENT_ERROR: {
        std::string message = "MQTT connection error";
        if (event->error_handle != nullptr) {
            if (event->error_handle->error_type == MQTT_ERROR_TYPE_CONNECTION_REFUSED) {
                message += ": broker refused connection (" +
                           std::to_string(event->error_handle->connect_return_code) + ")";
            } else if (event->error_handle->esp_tls_last_esp_err != ESP_OK) {
                message += ": ";
                message += esp_err_to_name(event->error_handle->esp_tls_last_esp_err);
            } else if (event->error_handle->esp_transport_sock_errno != 0) {
                message += ": socket errno ";
                message += std::to_string(event->error_handle->esp_transport_sock_errno);
            }
        }
        mqtt_set_runtime_state("error", false, message);
        ESP_LOGW(kTag, "%s", message.c_str());
        break;
    }
    case MQTT_EVENT_DATA:
        if (event->topic != nullptr && event->data != nullptr &&
            event->topic_len == static_cast<int>(g_mqtt_client_storage.birth_topic.size()) &&
            std::memcmp(event->topic,
                        g_mqtt_client_storage.birth_topic.data(),
                        g_mqtt_client_storage.birth_topic.size()) == 0 &&
            event->current_data_offset == 0 && event->data_len == event->total_data_len &&
            std::string_view(event->data, static_cast<size_t>(event->data_len)) == "online") {
            mqtt_request_discovery();
        }
        break;
    default:
        break;
    }
}

void mqtt_prepare_client_storage(const MqttConfig &config)
{
    g_mqtt_client_storage = {};
    g_mqtt_client_storage.config = config;
    const std::string mac_id = mqtt_device_mac_id();
    g_mqtt_client_storage.device_id = "zigbee_mirror_" + mac_id;
    g_mqtt_client_storage.client_id = "zigbee-mirror-" + mac_id;
    g_mqtt_client_storage.effective_base_topic = mqtt_effective_base_topic(config);
    g_mqtt_client_storage.availability_topic = g_mqtt_client_storage.effective_base_topic + "/availability";
    g_mqtt_client_storage.state_topic = g_mqtt_client_storage.effective_base_topic + "/state";
    g_mqtt_client_storage.events_topic = g_mqtt_client_storage.effective_base_topic + "/events";
    g_mqtt_client_storage.discovery_topic = config.discovery_prefix + "/device/" +
                                              g_mqtt_client_storage.device_id + "/config";
    g_mqtt_client_storage.birth_topic = config.discovery_prefix + "/status";
}

esp_err_t mqtt_start_client(const MqttConfig &config)
{
    mqtt_prepare_client_storage(config);
    esp_mqtt_client_config_t client_config = {};
    client_config.broker.address.hostname = g_mqtt_client_storage.config.host.c_str();
    client_config.broker.address.port = g_mqtt_client_storage.config.port;
    client_config.broker.address.transport = g_mqtt_client_storage.config.tls
                                                 ? MQTT_TRANSPORT_OVER_SSL
                                                 : MQTT_TRANSPORT_OVER_TCP;
    if (g_mqtt_client_storage.config.tls) {
        if (g_mqtt_client_storage.config.ca_cert_pem.empty()) {
            client_config.broker.verification.crt_bundle_attach = esp_crt_bundle_attach;
        } else {
            client_config.broker.verification.certificate =
                g_mqtt_client_storage.config.ca_cert_pem.c_str();
        }
        client_config.broker.verification.skip_cert_common_name_check =
            g_mqtt_client_storage.config.skip_cert_common_name_check;
    }
    client_config.credentials.client_id = g_mqtt_client_storage.client_id.c_str();
    client_config.credentials.username = g_mqtt_client_storage.config.username.empty()
                                             ? nullptr
                                             : g_mqtt_client_storage.config.username.c_str();
    client_config.credentials.authentication.password = g_mqtt_client_storage.config.password.empty()
                                                            ? nullptr
                                                            : g_mqtt_client_storage.config.password.c_str();
    client_config.session.protocol_ver = MQTT_PROTOCOL_V_3_1_1;
    client_config.session.keepalive = 60;
    client_config.session.last_will.topic = g_mqtt_client_storage.availability_topic.c_str();
    client_config.session.last_will.msg = "offline";
    client_config.session.last_will.qos = 1;
    client_config.session.last_will.retain = 1;
    client_config.network.reconnect_timeout_ms = 5000;
    client_config.network.timeout_ms = 10000;
    client_config.task.stack_size = 6144;
    client_config.buffer.size = 12288;
    client_config.buffer.out_size = 12288;
    client_config.outbox.limit = 32768;

    g_mqtt.client = esp_mqtt_client_init(&client_config);
    if (g_mqtt.client == nullptr) {
        mqtt_set_runtime_state("error", false, "MQTT client initialization failed");
        return ESP_ERR_NO_MEM;
    }
    esp_err_t err = esp_mqtt_client_register_event(g_mqtt.client,
                                                    MQTT_EVENT_ANY,
                                                    mqtt_event_handler,
                                                    nullptr);
    if (err == ESP_OK) {
        mqtt_set_runtime_state("connecting", false);
        err = esp_mqtt_client_start(g_mqtt.client);
    }
    if (err != ESP_OK) {
        esp_mqtt_client_destroy(g_mqtt.client);
        g_mqtt.client = nullptr;
        mqtt_set_runtime_state("error", false, std::string("MQTT start failed: ") + esp_err_to_name(err));
    }
    return err;
}

void mqtt_stop_client(bool clear_discovery)
{
    if (g_mqtt.client == nullptr) {
        return;
    }
    const MqttRuntimeSnapshot runtime = mqtt_runtime_snapshot();
    if (runtime.connected) {
        if (clear_discovery) {
            esp_mqtt_client_publish(g_mqtt.client,
                                    g_mqtt_client_storage.discovery_topic.c_str(),
                                    "",
                                    0,
                                    1,
                                    1);
        }
        esp_mqtt_client_publish(g_mqtt.client,
                                g_mqtt_client_storage.availability_topic.c_str(),
                                "offline",
                                0,
                                1,
                                1);
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    esp_mqtt_client_stop(g_mqtt.client);
    esp_mqtt_client_destroy(g_mqtt.client);
    g_mqtt.client = nullptr;
    g_mqtt_client_storage = {};
}

int mqtt_enqueue(const std::string &topic,
                 const std::string &payload,
                 int qos,
                 bool retain)
{
    if (g_mqtt.client == nullptr || !mqtt_runtime_snapshot().connected) {
        return -1;
    }
    const int message_id = esp_mqtt_client_enqueue(g_mqtt.client,
                                                    topic.c_str(),
                                                    payload.c_str(),
                                                    static_cast<int>(payload.size()),
                                                    qos,
                                                    retain ? 1 : 0,
                                                    qos > 0);
    if (message_id >= 0) {
        mqtt_record_publish();
    }
    return message_id;
}

void mqtt_refresh_h2_telemetry()
{
    const std::string transport = read_h2_link_transport();
    if (transport != kH2LinkTransportUartGpio || !g_h2_uart.installed) {
        update_h2_telemetry(nullptr, "H2 UART transport is unavailable", false);
        return;
    }
    H2UartLockGuard lock;
    if (!lock.take(100)) {
        return;
    }
    uart_flush_input(h2_uart_port());
    static uint16_t sequence = 12000;
    H2RuntimeInfo status;
    const esp_err_t err = h2_uart_query_info(sequence++,
                                             ZM_H2_UART_AUTOTUNE_PROBE_TIMEOUT_MS,
                                             &status);
    if (sequence < 12000) sequence = 12000;
    if (err == ESP_OK) {
        update_h2_telemetry(&status.info, {}, false);
    } else {
        update_h2_telemetry(nullptr,
                            status.message.empty() ? esp_err_to_name(err) : status.message,
                            false);
    }
}

zigbee_mirror::MqttTelemetry mqtt_collect_telemetry()
{
    zigbee_mirror::MqttTelemetry telemetry;
    const zigbee_mirror::BridgeConfig config = read_bridge_config();
    const HaRuntimeStatus ha = ha_runtime_snapshot();
    const H2TelemetrySnapshot h2 = h2_telemetry_snapshot();
    const OnlineUpdateRuntime update = online_update_snapshot();
    const int64_t now_us = esp_timer_get_time();

    telemetry.ha_connected = ha.state == HaRuntimeState::Connected &&
                             ha.ws_connected && ha.ws_authenticated && ha.ws_subscribed;
    telemetry.h2_connected = h2.known && h2.reachable;
    telemetry.zigbee_joined = telemetry.h2_connected && h2.zigbee_joined;
    telemetry.mapping_count = static_cast<uint32_t>(config.mappings.size());
    telemetry.active_endpoint_count = h2.active_endpoint_count;
    telemetry.p4_version = ZM_FIRMWARE_VERSION;
    telemetry.h2_version = h2.firmware_version.empty() ? "unknown" : h2.firmware_version;
    telemetry.update_available = update.p4_update_available || update.h2_update_available;
    telemetry.uptime_seconds = static_cast<uint64_t>(now_us / 1000000LL);

    for (const zigbee_mirror::Mapping &mapping : config.mappings) {
        if (mapping.domain != zigbee_mirror::EntityDomain::Switch &&
            mapping.domain != zigbee_mirror::EntityDomain::Light) {
            continue;
        }
        const H2ReportedEndpointState h2_state = h2_reported_endpoint_state_snapshot(mapping.endpoint_id);
        const HaConfirmedEndpointState ha_state = ha_confirmed_endpoint_state_snapshot(mapping.endpoint_id);
        const bool stale = !h2_state.valid || h2_state.received_at_us <= 0 ||
                           now_us - h2_state.received_at_us >
                               static_cast<int64_t>(ZM_H2_STATE_STALE_AFTER_MS) * 1000LL;
        if (stale) {
            ++telemetry.stale_endpoint_count;
        } else if (ha_state.valid && h2_state.on != ha_state.on) {
            ++telemetry.out_of_sync_count;
        }
    }
    telemetry.sync_problem = telemetry.stale_endpoint_count > 0 || telemetry.out_of_sync_count > 0;
    telemetry.bridge_ready = config.setup_completed && telemetry.ha_connected &&
                             telemetry.h2_connected && telemetry.zigbee_joined &&
                             telemetry.mapping_count > 0 && !telemetry.sync_problem;
    if (!h2.last_error.empty()) {
        telemetry.last_error = h2.last_error;
    } else if (!update.error.empty()) {
        telemetry.last_error = update.error;
    }
    return telemetry;
}

void mqtt_publish_change_event(const char *type, bool value)
{
    const std::string payload = std::string("{\"type\":\"") + type +
                                "\",\"state\":\"" + (value ? "on" : "off") +
                                "\",\"uptimeMs\":" +
                                std::to_string(static_cast<unsigned long long>(esp_timer_get_time() / 1000LL)) + "}";
    mqtt_enqueue(g_mqtt_client_storage.events_topic, payload, 0, false);
}

void mqtt_publish_telemetry(const MqttConfig &config,
                            bool publish_discovery,
                            bool refresh_h2,
                            zigbee_mirror::MqttTelemetry *previous,
                            bool *has_previous)
{
    if (refresh_h2) {
        mqtt_refresh_h2_telemetry();
    }
    if (publish_discovery) {
        const zigbee_mirror::BridgeConfig bridge = read_bridge_config();
        const std::string discovery = zigbee_mirror::mqtt_device_discovery_to_json(
            g_mqtt_client_storage.device_id,
            bridge.device_name,
            g_mqtt_client_storage.effective_base_topic,
            ZM_FIRMWARE_VERSION);
        mqtt_enqueue(g_mqtt_client_storage.discovery_topic, discovery, 1, false);
        mqtt_enqueue(g_mqtt_client_storage.availability_topic, "online", 1, true);
    }

    const zigbee_mirror::MqttTelemetry telemetry = mqtt_collect_telemetry();
    mqtt_enqueue(g_mqtt_client_storage.state_topic,
                 zigbee_mirror::mqtt_telemetry_to_json(telemetry),
                 1,
                 false);
    if (previous != nullptr && has_previous != nullptr && *has_previous) {
        if (previous->bridge_ready != telemetry.bridge_ready) {
            mqtt_publish_change_event("bridge_ready", telemetry.bridge_ready);
        }
        if (previous->ha_connected != telemetry.ha_connected) {
            mqtt_publish_change_event("ha_connection", telemetry.ha_connected);
        }
        if (previous->h2_connected != telemetry.h2_connected) {
            mqtt_publish_change_event("h2_connection", telemetry.h2_connected);
        }
        if (previous->zigbee_joined != telemetry.zigbee_joined) {
            mqtt_publish_change_event("zigbee_network", telemetry.zigbee_joined);
        }
        if (previous->sync_problem != telemetry.sync_problem) {
            mqtt_publish_change_event("sync_problem", telemetry.sync_problem);
        }
        if (previous->update_available != telemetry.update_available) {
            mqtt_publish_change_event("update_available", telemetry.update_available);
        }
    }
    if (previous != nullptr && has_previous != nullptr) {
        *previous = telemetry;
        *has_previous = true;
    }
    (void)config;
}

void mqtt_manager_task(void *arg)
{
    (void)arg;
    zigbee_mirror::MqttTelemetry previous;
    bool has_previous = false;
    int64_t last_publish_us = 0;
    int64_t last_heartbeat_us = 0;

    while (true) {
        MqttConfig config = read_mqtt_config();
        bool restart = false;
        bool publish = false;
        bool discovery = false;
        mqtt_take_request_flags(&restart, &publish, &discovery);

        if (restart || (!config.enabled && g_mqtt.client != nullptr)) {
            mqtt_stop_client(true);
            has_previous = false;
            last_publish_us = 0;
            last_heartbeat_us = 0;
        }
        if (!config.enabled) {
            mqtt_set_runtime_state("disabled", false);
            ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(5000));
            continue;
        }
        if (!ethernet_ipv4_ready()) {
            mqtt_set_runtime_state("waiting_network", false);
            wait_for_ethernet_ipv4_ready("MQTT", kMqttNetworkWaitMs);
            continue;
        }
        if (g_mqtt.client == nullptr && mqtt_start_client(config) != ESP_OK) {
            ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(5000));
            continue;
        }

        const MqttRuntimeSnapshot runtime = mqtt_runtime_snapshot();
        if (!runtime.connected) {
            ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(1000));
            continue;
        }

        const int64_t now_us = esp_timer_get_time();
        const int64_t heartbeat_us = static_cast<int64_t>(config.heartbeat_seconds) * 1000000LL;
        const bool heartbeat_due = last_heartbeat_us == 0 || now_us - last_heartbeat_us >= heartbeat_us;
        if (!publish && !discovery && !heartbeat_due) {
            const int64_t remaining_us = heartbeat_us - (now_us - last_heartbeat_us);
            ulTaskNotifyTake(pdTRUE,
                             pdMS_TO_TICKS(static_cast<uint32_t>(std::max<int64_t>(1, remaining_us / 1000LL))));
            continue;
        }
        if (last_publish_us > 0 && now_us - last_publish_us <
                                       static_cast<int64_t>(kMqttMinimumPublishIntervalMs) * 1000LL) {
            vTaskDelay(pdMS_TO_TICKS(kMqttMinimumPublishIntervalMs));
        }

        mqtt_publish_telemetry(config,
                               discovery,
                               heartbeat_due || discovery,
                               &previous,
                               &has_previous);
        last_publish_us = esp_timer_get_time();
        if (heartbeat_due || discovery) {
            last_heartbeat_us = last_publish_us;
        }
    }
}

std::string mqtt_response_json()
{
    const MqttConfig config = read_mqtt_config();
    const MqttRuntimeSnapshot runtime = mqtt_runtime_snapshot();
    const std::string mac_id = mqtt_device_mac_id();
    const std::string device_id = "zigbee_mirror_" + mac_id;
    const std::string base_topic = mqtt_effective_base_topic(config);
    const int64_t now_us = esp_timer_get_time();
    const uint64_t connected_ms = runtime.connected_at_us > 0 && now_us >= runtime.connected_at_us
                                      ? static_cast<uint64_t>((now_us - runtime.connected_at_us) / 1000LL)
                                      : 0;
    const uint64_t published_ms = runtime.last_publish_at_us > 0
                                      ? static_cast<uint64_t>(runtime.last_publish_at_us / 1000LL)
                                      : 0;
    std::string body = "{\"ok\":true,\"config\":" + mqtt_config_to_json(config, false) +
                       ",\"status\":{\"state\":\"" + zigbee_mirror::json_escape(runtime.state) +
                       "\",\"connected\":" + (runtime.connected ? "true" : "false") +
                       ",\"lastError\":" + json_string_or_null(runtime.last_error) +
                       ",\"reconnectCount\":" + std::to_string(runtime.reconnect_count) +
                       ",\"publishCount\":" + std::to_string(runtime.publish_count) +
                       ",\"connectedUptimeMs\":" + std::to_string(connected_ms) +
                       ",\"lastPublishUptimeMs\":" + std::to_string(published_ms) +
                       ",\"deviceId\":\"" + device_id +
                       "\",\"effectiveBaseTopic\":\"" + zigbee_mirror::json_escape(base_topic) +
                       "\",\"availabilityTopic\":\"" + zigbee_mirror::json_escape(base_topic + "/availability") +
                       "\",\"stateTopic\":\"" + zigbee_mirror::json_escape(base_topic + "/state") +
                       "\",\"eventsTopic\":\"" + zigbee_mirror::json_escape(base_topic + "/events") +
                       "\",\"discoveryTopic\":\"" + zigbee_mirror::json_escape(
                           config.discovery_prefix + "/device/" + device_id + "/config") + "\"}}";
    return body;
}

esp_err_t mqtt_handler(httpd_req_t *req)
{
    if (require_api_auth(req, req->method != HTTP_GET) != ESP_OK) {
        return ESP_FAIL;
    }
    if (req->method == HTTP_GET) {
        return send_json(req, mqtt_response_json().c_str());
    }
    if (req->method != HTTP_PUT) {
        httpd_resp_send_err(req, HTTPD_405_METHOD_NOT_ALLOWED, "method not allowed");
        return ESP_FAIL;
    }

    std::string body;
    if (read_request_body(req, kMqttConfigJsonBodyLimit, &body) != ESP_OK) {
        return ESP_FAIL;
    }
    MqttConfig config = read_mqtt_config();
    std::string error;
    if (!apply_mqtt_config_json(body, &config, &error)) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, error.c_str());
        return ESP_FAIL;
    }
    const esp_err_t err = save_mqtt_config(config);
    if (err != ESP_OK) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, esp_err_to_name(err));
        return ESP_FAIL;
    }
    ESP_LOGI(kTag,
             "MQTT config saved: enabled=%s host=%s port=%u tls=%s user=%s password=%s discovery=%s base=%s heartbeat=%lus",
             config.enabled ? "true" : "false",
             config.host.empty() ? "(empty)" : config.host.c_str(),
             static_cast<unsigned>(config.port),
             config.tls ? "true" : "false",
             config.username.empty() ? "(empty)" : "(configured)",
             config.password_configured ? "configured" : "missing",
             config.discovery_prefix.c_str(),
             config.base_topic.empty() ? "(automatic)" : config.base_topic.c_str(),
             static_cast<unsigned long>(config.heartbeat_seconds));
    mqtt_request_restart(config);
    return send_json(req, mqtt_response_json().c_str());
}

void initialise_mqtt_runtime()
{
    if (g_mqtt.lock == nullptr) {
        g_mqtt.lock = xSemaphoreCreateMutex();
    }
    if (g_h2_telemetry_lock == nullptr) {
        g_h2_telemetry_lock = xSemaphoreCreateMutex();
    }
    if (g_mqtt.lock == nullptr || g_h2_telemetry_lock == nullptr) {
        ESP_LOGE(kTag, "failed to create MQTT runtime mutexes");
        return;
    }
    if (xTaskCreate(mqtt_manager_task,
                    "mqtt_manager",
                    kMqttManagerTaskStackSize,
                    nullptr,
                    tskIDLE_PRIORITY + 1,
                    &g_mqtt.manager_task) != pdPASS) {
        g_mqtt.manager_task = nullptr;
        ESP_LOGE(kTag, "failed to start MQTT manager task");
    }
}

void confirm_running_p4_firmware()
{
    for (int attempt = 0; attempt < 50 && g_http_server == nullptr; ++attempt) {
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    if (g_http_server == nullptr) {
        ESP_LOGE(kTag, "P4 image was not confirmed because the HTTP server did not start");
        return;
    }

    const esp_err_t err = esp_ota_mark_app_valid_cancel_rollback();
    if (err != ESP_OK && err != ESP_ERR_NOT_SUPPORTED) {
        ESP_LOGW(kTag, "failed to confirm running P4 image: %s", esp_err_to_name(err));
    }

    const std::string pending = read_nvs_string(kUpdateNvsNamespace,
                                                kUpdatePendingVersionNvsKey,
                                                {});
    const std::string current = esp_app_get_description()->version;
    if (!pending.empty() && pending == current) {
        save_online_update_version(kUpdateLastInstalledVersionNvsKey, current);
        save_online_update_version(kUpdatePendingVersionNvsKey, {});
        ESP_LOGI(kTag, "confirmed signed online update version %s", current.c_str());
    }
}

esp_err_t register_route(httpd_handle_t server, const char *uri, httpd_method_t method, esp_err_t (*handler)(httpd_req_t *))
{
    httpd_uri_t route = {};
    route.uri = uri;
    route.method = method;
    route.handler = handler;
    route.user_ctx = nullptr;

    const esp_err_t err = httpd_register_uri_handler(server, &route);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "failed to register HTTP route %s: %s", uri, esp_err_to_name(err));
    }

    return err;
}

httpd_handle_t start_http_server()
{
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.uri_match_fn = httpd_uri_match_wildcard;
    config.recv_wait_timeout = 30;
    config.send_wait_timeout = 30;
    config.stack_size = 8192;
    // esp_http_server reserves three sockets internally; exceeding the remaining LWIP sockets aborts httpd_start.
    config.max_open_sockets = std::max(1, std::min(kHttpDesiredMaxOpenSockets,
                                                   CONFIG_LWIP_MAX_SOCKETS - kHttpdReservedSockets));
    config.max_uri_handlers = kHttpMaxUriHandlers;
    ESP_LOGI(kTag,
             "starting web server: max_open_sockets=%d lwip_max_sockets=%d max_uri_handlers=%d",
             config.max_open_sockets,
             CONFIG_LWIP_MAX_SOCKETS,
             config.max_uri_handlers);

    httpd_handle_t server = nullptr;
    const esp_err_t err = httpd_start(&server, &config);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "httpd_start failed: %s", esp_err_to_name(err));
        return nullptr;
    }

    auto add_route = [server](const char *uri, httpd_method_t method, esp_err_t (*handler)(httpd_req_t *)) -> bool {
        return register_route(server, uri, method, handler) == ESP_OK;
    };

    if (!add_route("/api/health", HTTP_GET, health_handler) ||
        !add_route("/api/auth/status", HTTP_GET, auth_status_handler) ||
        !add_route("/api/auth/setup", HTTP_POST, auth_setup_handler) ||
        !add_route("/api/auth/login", HTTP_POST, auth_login_handler) ||
        !add_route("/api/auth/logout", HTTP_POST, auth_logout_handler) ||
        !add_route("/api/network", static_cast<httpd_method_t>(HTTP_ANY), network_handler) ||
        !add_route("/api/mqtt", static_cast<httpd_method_t>(HTTP_ANY), mqtt_handler) ||
        !add_route("/api/config", HTTP_GET, config_handler) ||
        !add_route("/api/config", HTTP_PUT, config_put_handler) ||
        !add_route("/api/config/backup", HTTP_GET, config_backup_handler) ||
        !add_route("/api/mappings", HTTP_PUT, mappings_put_handler) ||
        !add_route("/api/ha/connect-test", HTTP_POST, ha_connect_test_handler) ||
        !add_route("/api/ha/entities", HTTP_GET, ha_entities_get_handler) ||
        !add_route("/api/devices", static_cast<httpd_method_t>(HTTP_ANY), device_handler) ||
        !add_route("/api/h2/link-config", HTTP_GET, h2_link_config_get_handler) ||
        !add_route("/api/h2/link-config", HTTP_PUT, h2_link_config_put_handler) ||
        !add_route("/api/h2/status", HTTP_GET, h2_status_get_handler) ||
        !add_route("/api/h2/restart", HTTP_POST, h2_restart_handler) ||
        !add_route("/api/zigbee", HTTP_POST, zigbee_handler) ||
        !add_route("/api/p4/usb-mode", HTTP_GET, p4_usb_mode_get_handler) ||
        !add_route("/api/p4/usb-mode", HTTP_PUT, p4_usb_mode_put_handler) ||
        !add_route("/api/p4/usb/devices", HTTP_GET, p4_usb_devices_get_handler) ||
        !add_route("/api/p4/logs", HTTP_GET, p4_logs_get_handler) ||
        !add_route("/api/p4/logs/events", HTTP_GET, p4_logs_events_handler) ||
        !add_route("/api/p4/restart", HTTP_POST, p4_restart_handler) ||
        !add_route("/api/ota/status", HTTP_GET, ota_status_handler) ||
        !add_route("/api/ota/p4", HTTP_POST, p4_ota_upload_handler) ||
        !add_route("/api/firmware/h2", HTTP_POST, h2_firmware_upload_handler) ||
        !add_route("/api/update", static_cast<httpd_method_t>(HTTP_ANY), online_update_handler) ||
        !add_route("/*", HTTP_GET, index_handler)) {
        httpd_stop(server);
        return nullptr;
    }

    return server;
}

void http_server_supervisor_task(void *arg)
{
    (void)arg;

    while (g_http_server == nullptr) {
        g_http_server = start_http_server();
        if (g_http_server != nullptr) {
            ESP_LOGI(kTag, "web server started");
            break;
        }

        ESP_LOGW(kTag,
                 "web server start failed; retrying in %lu ms",
                 static_cast<unsigned long>(kHttpRestartDelayMs));
        vTaskDelay(pdMS_TO_TICKS(kHttpRestartDelayMs));
    }

    g_http_supervisor_task = nullptr;
    vTaskDelete(nullptr);
}

void start_http_server_supervisor()
{
    if (g_http_server != nullptr || g_http_supervisor_task != nullptr) {
        return;
    }

    if (xTaskCreate(http_server_supervisor_task,
                    "http_super",
                    kHttpSupervisorTaskStackSize,
                    nullptr,
                    tskIDLE_PRIORITY + 1,
                    &g_http_supervisor_task) != pdPASS) {
        ESP_LOGE(kTag, "failed to start HTTP supervisor task; trying HTTP start inline");
        g_http_server = start_http_server();
        if (g_http_server != nullptr) {
            ESP_LOGI(kTag, "web server started");
        } else {
            ESP_LOGE(kTag, "web server not running");
        }
    }
}

void eth_event_handler(void *arg, esp_event_base_t event_base, int32_t event_id, void *event_data)
{
    (void)arg;
    (void)event_base;

    esp_eth_handle_t eth_handle = nullptr;
    if (event_data != nullptr) {
        eth_handle = *static_cast<esp_eth_handle_t *>(event_data);
    }

    switch (event_id) {
    case ETHERNET_EVENT_CONNECTED: {
        uint8_t mac_addr[6] = {};
        if (eth_handle != nullptr && esp_eth_ioctl(eth_handle, ETH_CMD_G_MAC_ADDR, mac_addr) == ESP_OK) {
            std::memcpy(g_eth.mac_address.data(), mac_addr, sizeof(mac_addr));
            g_eth.mac_configured = true;
            ESP_LOGI(kTag,
                     "Ethernet link up, MAC %02x:%02x:%02x:%02x:%02x:%02x",
                     mac_addr[0],
                     mac_addr[1],
                     mac_addr[2],
                     mac_addr[3],
                     mac_addr[4],
                     mac_addr[5]);
        } else {
            ESP_LOGI(kTag, "Ethernet link up");
        }
        g_eth.link_up = true;
        clear_ethernet_ipv4_ready();
        break;
    }
    case ETHERNET_EVENT_DISCONNECTED:
        g_eth.link_up = false;
        clear_ethernet_ipv4_ready();
        ESP_LOGW(kTag, "Ethernet link down");
        break;
    case ETHERNET_EVENT_START:
        g_eth.started = true;
        clear_ethernet_ipv4_ready();
        ESP_LOGI(kTag, "Ethernet started");
        break;
    case ETHERNET_EVENT_STOP:
        g_eth.started = false;
        g_eth.link_up = false;
        clear_ethernet_ipv4_ready();
        ESP_LOGI(kTag, "Ethernet stopped");
        break;
    default:
        break;
    }
}

void got_ip_event_handler(void *arg, esp_event_base_t event_base, int32_t event_id, void *event_data)
{
    (void)arg;
    (void)event_base;
    (void)event_id;

    if (event_data == nullptr) {
        clear_ethernet_ipv4_ready();
        ESP_LOGW(kTag, "Ethernet IP event without event data");
        return;
    }

    ip_event_got_ip_t *event = static_cast<ip_event_got_ip_t *>(event_data);
    const esp_netif_ip_info_t *ip_info = &event->ip_info;

    const char *hostname = nullptr;
    if (esp_netif_get_hostname(event->esp_netif, &hostname) != ESP_OK || hostname == nullptr) {
        hostname = "unknown";
    }

    ESP_LOGI(kTag, "Ethernet network configuration");
    ESP_LOGI(kTag, "  hostname: %s", hostname);
    ESP_LOGI(kTag, "  IPv4:     " IPSTR, IP2STR(&ip_info->ip));
    ESP_LOGI(kTag, "  netmask:  " IPSTR, IP2STR(&ip_info->netmask));
    ESP_LOGI(kTag, "  gateway:  " IPSTR, IP2STR(&ip_info->gw));
    ESP_LOGI(kTag, "  web UI:   http://" IPSTR "/", IP2STR(&ip_info->ip));

    const NetworkConfig network_config = read_network_config();
    const esp_err_t dns_err = apply_network_dns_config(event->esp_netif, network_config);
    if (dns_err != ESP_OK) {
        ESP_LOGW(kTag, "failed to apply configured DNS after IP event: %s", esp_err_to_name(dns_err));
    }

    set_ethernet_ipv4_ready(ip_info->ip);
}

void lost_ip_event_handler(void *arg, esp_event_base_t event_base, int32_t event_id, void *event_data)
{
    (void)arg;
    (void)event_base;
    (void)event_id;
    (void)event_data;

    clear_ethernet_ipv4_ready();
    ESP_LOGW(kTag, "Ethernet IPv4 lost");
}

eth_esp32_emac_config_t default_p4_emac_config()
{
    eth_esp32_emac_config_t config = {};
    config.smi_gpio.mdc_num = 31;
    config.smi_gpio.mdio_num = 52;
    config.interface = EMAC_DATA_INTERFACE_RMII;
    config.clock_config.rmii.clock_mode = EMAC_CLK_EXT_IN;
    config.clock_config.rmii.clock_gpio = static_cast<emac_rmii_clock_gpio_t>(50);
    config.dma_burst_len = ETH_DMA_BURST_LEN_32;
    config.intr_priority = 0;
    config.emac_dataif_gpio.rmii.tx_en_num = 49;
    config.emac_dataif_gpio.rmii.txd0_num = 34;
    config.emac_dataif_gpio.rmii.txd1_num = 35;
    config.emac_dataif_gpio.rmii.crs_dv_num = 28;
    config.emac_dataif_gpio.rmii.rxd0_num = 29;
    config.emac_dataif_gpio.rmii.rxd1_num = 30;
    config.clock_config_out_in.rmii.clock_mode = EMAC_CLK_EXT_IN;
    config.clock_config_out_in.rmii.clock_gpio = static_cast<emac_rmii_clock_gpio_t>(-1);
    config.mdc_freq_hz = 0;
    return config;
}

esp_err_t initialise_ethernet()
{
    ESP_RETURN_ON_ERROR(esp_netif_init(), kTag, "esp_netif_init failed");

    if (g_network_event_group == nullptr) {
        g_network_event_group = xEventGroupCreate();
        if (g_network_event_group == nullptr) {
            ESP_LOGE(kTag, "failed to create network ready event group");
            return ESP_ERR_NO_MEM;
        }
    }
    clear_ethernet_ipv4_ready();

    esp_err_t err = esp_event_loop_create_default();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(kTag, "esp_event_loop_create_default failed: %s", esp_err_to_name(err));
        return err;
    }

    ESP_RETURN_ON_ERROR(esp_event_handler_register(ETH_EVENT, ESP_EVENT_ANY_ID, eth_event_handler, nullptr),
                        kTag,
                        "ETH event handler registration failed");
    ESP_RETURN_ON_ERROR(esp_event_handler_register(IP_EVENT, IP_EVENT_ETH_GOT_IP, got_ip_event_handler, nullptr),
                        kTag,
                        "IP event handler registration failed");
    ESP_RETURN_ON_ERROR(esp_event_handler_register(IP_EVENT, IP_EVENT_ETH_LOST_IP, lost_ip_event_handler, nullptr),
                        kTag,
                        "IP lost event handler registration failed");

    esp_netif_config_t netif_config = ESP_NETIF_DEFAULT_ETH();
    g_eth.netif = esp_netif_new(&netif_config);
    if (g_eth.netif == nullptr) {
        ESP_LOGE(kTag, "esp_netif_new failed");
        return ESP_ERR_NO_MEM;
    }

    eth_mac_config_t mac_config = ETH_MAC_DEFAULT_CONFIG();
    mac_config.rx_task_stack_size = ZM_ETH_RX_TASK_STACK_SIZE;

    eth_phy_config_t phy_config = ETH_PHY_DEFAULT_CONFIG();
    phy_config.phy_addr = ZM_ETH_PHY_ADDR;
    phy_config.reset_gpio_num = ZM_ETH_PHY_RST_GPIO;

    eth_esp32_emac_config_t emac_config = default_p4_emac_config();
    if (ZM_ETH_MDC_GPIO >= 0) {
        emac_config.smi_gpio.mdc_num = ZM_ETH_MDC_GPIO;
    }
    if (ZM_ETH_MDIO_GPIO >= 0) {
        emac_config.smi_gpio.mdio_num = ZM_ETH_MDIO_GPIO;
    }

    ESP_LOGI(kTag,
             "Ethernet init: PHY=IP101 addr=%d reset_gpio=%d mdc_gpio=%d mdio_gpio=%d",
             ZM_ETH_PHY_ADDR,
             ZM_ETH_PHY_RST_GPIO,
             ZM_ETH_MDC_GPIO,
             ZM_ETH_MDIO_GPIO);

    g_eth.mac = esp_eth_mac_new_esp32(&emac_config, &mac_config);
    if (g_eth.mac == nullptr) {
        ESP_LOGE(kTag, "esp_eth_mac_new_esp32 failed");
        return ESP_ERR_NO_MEM;
    }

    g_eth.phy = esp_eth_phy_new_ip101(&phy_config);
    if (g_eth.phy == nullptr) {
        ESP_LOGE(kTag, "esp_eth_phy_new_ip101 failed");
        return ESP_ERR_NO_MEM;
    }

    esp_eth_config_t eth_config = ETH_DEFAULT_CONFIG(g_eth.mac, g_eth.phy);
    ESP_RETURN_ON_ERROR(esp_eth_driver_install(&eth_config, &g_eth.handle), kTag, "esp_eth_driver_install failed");

    g_eth.glue = esp_eth_new_netif_glue(g_eth.handle);
    if (g_eth.glue == nullptr) {
        ESP_LOGE(kTag, "esp_eth_new_netif_glue failed");
        return ESP_ERR_NO_MEM;
    }

    ESP_RETURN_ON_ERROR(esp_netif_attach(g_eth.netif, g_eth.glue), kTag, "esp_netif_attach failed");

    const NetworkConfig network_config = read_network_config();
    const esp_err_t network_config_err = apply_network_config_to_netif(g_eth.netif, network_config);
    if (network_config_err != ESP_OK) {
        ESP_LOGW(kTag, "network config was not applied; continuing with default DHCP: %s", esp_err_to_name(network_config_err));
    } else {
        ESP_LOGI(kTag,
                 "network config applied: mode=%s hostname=%s ipv4=%s",
                 network_config.mode.c_str(),
                 network_config.hostname.empty() ? "(default)" : network_config.hostname.c_str(),
                 network_config.mode == kNetworkModeStatic ? network_config.ipv4_address.c_str() : "(dhcp)");
    }

    ESP_RETURN_ON_ERROR(esp_eth_start(g_eth.handle), kTag, "esp_eth_start failed");

    return ESP_OK;
}

void initialise_nvs()
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);
}

void smoke_test_core_logic()
{
    zigbee_mirror::MirrorRegistry registry;
    std::vector<zigbee_mirror::Mapping> mappings = {
        {1, zigbee_mirror::EntityDomain::Switch, zigbee_mirror::SensorKind::Generic, "Demo switch", "switch.demo"}
    };

    std::string error;
    if (!registry.set_mappings(mappings, &error)) {
        ESP_LOGE(kTag, "default mapping failed validation: %s", error.c_str());
        return;
    }

    zigbee_mirror::HaServiceCall call;
    if (registry.command_to_ha({1, true, false, 0}, &call, &error)) {
        ESP_LOGI(kTag, "core ready: endpoint %u maps to %s.%s(%s)",
                 call.endpoint_id,
                 call.domain.c_str(),
                 call.service.c_str(),
                 call.entity_id.c_str());
    }
}

void p4_debug_heartbeat_task(void *arg)
{
    (void)arg;

    while (true) {
        vTaskDelay(pdMS_TO_TICKS(ZM_P4_DEBUG_HEARTBEAT_MS));

        const std::string stored_usb_mode = read_p4_usb_mode();
        const std::string h2_transport = read_h2_link_transport();
        const esp_app_desc_t *app = esp_app_get_description();
        const char *idf_version = app != nullptr && app->idf_ver[0] != '\0' ? app->idf_ver : "unknown";

        ESP_LOGI(kTag,
                 "debug heartbeat: usb=%s uptime=%lums fw=%s version=%s build=%s idf=%s net=%s activeUsb=%s storedUsb=%s h2Transport=%s usbHost=%s h2Uart=%s uart%d tx=GPIO%d rx=GPIO%d baud=%d lastErr=%s",
                 usb_serial_jtag_is_connected() ? "connected" : "disconnected",
                 static_cast<unsigned long>(esp_timer_get_time() / 1000ULL),
                 ZM_FIRMWARE_NAME,
                 ZM_FIRMWARE_VERSION,
                 ZM_BUILD_TIMESTAMP,
                 idf_version,
                 ethernet_ready_state(),
                 g_usb.active_mode.c_str(),
                 stored_usb_mode.c_str(),
                 h2_transport.c_str(),
                 g_usb.host_installed ? "installed" : "off",
                 g_h2_uart.installed ? "installed" : "off",
                 ZM_H2_UART_PORT,
                 ZM_H2_UART_TX_GPIO,
                 ZM_H2_UART_RX_GPIO,
                 g_h2_uart.active_baud,
                 esp_err_to_name(g_h2_uart.last_error));

        if (g_h2_uart.last_query_valid) {
            const H2UartQueryDiagnostics &query = g_h2_uart.last_query;
            ESP_LOGI(kTag,
                     "debug h2 query: reachable=%s message=%s seq=%u baud=%lu txBytes=%lu rxBytes=%lu rxReads=%lu frames=%lu matching=%lu ignored=%lu unexpected=%lu lastType=%lu lastUnexpected=%lu rxMatchesTx=%s crc=%lu protocol=%lu parse=%lu",
                     g_h2_uart.last_query_reachable ? "true" : "false",
                     g_h2_uart.last_query_message.c_str(),
                     query.sequence,
                     static_cast<unsigned long>(query.baud),
                     static_cast<unsigned long>(query.tx_bytes),
                     static_cast<unsigned long>(query.rx_bytes),
                     static_cast<unsigned long>(query.rx_reads),
                     static_cast<unsigned long>(query.frames),
                     static_cast<unsigned long>(query.matching_frames),
                     static_cast<unsigned long>(query.ignored_frames),
                     static_cast<unsigned long>(query.unexpected_frames),
                     static_cast<unsigned long>(query.last_frame_type),
                     static_cast<unsigned long>(query.last_unexpected_frame_type),
                     query.rx_matches_tx_prefix ? "true" : "false",
                     static_cast<unsigned long>(query.crc_errors),
                     static_cast<unsigned long>(query.protocol_errors),
                     static_cast<unsigned long>(query.parse_errors));
            ESP_LOGI(kTag,
                     "debug h2 query raw: tx=%s rx_first=%s",
                     query.tx_hex.c_str(),
                     query.rx_first_read_hex.c_str());
        } else {
            ESP_LOGI(kTag, "debug h2 query: no status query has completed yet");
        }
    }
}

void h2_endpoint_startup_sync_task(void *arg)
{
    (void)arg;
    vTaskDelay(pdMS_TO_TICKS(1500));

    const zigbee_mirror::BridgeConfig config = read_bridge_config();
    if (config.mappings.empty()) {
        ESP_LOGI(kTag, "H2 endpoint startup sync skipped: no mappings configured");
        vTaskDelete(nullptr);
        return;
    }

    const H2EndpointSyncResult sync = h2_uart_sync_endpoint_config(config.mappings);
    if (sync.ok) {
        ESP_LOGI(kTag,
                 "H2 endpoint startup sync complete: mappings=%lu seq=%u message=%s",
                 static_cast<unsigned long>(sync.mapping_count),
                 sync.sequence,
                 sync.message.c_str());
    } else {
        ESP_LOGW(kTag,
                 "H2 endpoint startup sync did not complete: skipped=%s attempted=%s err=%s message=%s",
                 sync.skipped ? "true" : "false",
                 sync.attempted ? "true" : "false",
                 esp_err_to_name(sync.err),
                 sync.message.c_str());
    }

    vTaskDelete(nullptr);
}

void schedule_h2_endpoint_startup_sync()
{
    if (!g_h2_uart.installed) {
        ESP_LOGI(kTag, "H2 endpoint startup sync skipped: UART runtime is not active");
        return;
    }

    if (xTaskCreate(h2_endpoint_startup_sync_task,
                    "h2_ep_sync",
                    ZM_H2_ENDPOINT_SYNC_TASK_STACK_SIZE,
                    nullptr,
                    tskIDLE_PRIORITY + 1,
                    nullptr) != pdPASS) {
        ESP_LOGE(kTag, "failed to start H2 endpoint startup sync task");
    }
}

void start_debug_heartbeat()
{
    if (xTaskCreate(p4_debug_heartbeat_task,
                    "p4_debug",
                    ZM_P4_DEBUG_TASK_STACK_SIZE,
                    nullptr,
                    tskIDLE_PRIORITY + 1,
                    nullptr) != pdPASS) {
        ESP_LOGE(kTag, "failed to start P4 debug heartbeat task");
    }
}

void initialise_auth_runtime()
{
    if (g_auth_lock == nullptr) {
        g_auth_lock = xSemaphoreCreateMutex();
    }
    if (g_auth_lock == nullptr) {
        ESP_LOGE(kTag, "failed to create auth runtime mutex");
        return;
    }

    const AuthConfig auth_config = read_auth_config();
    ESP_LOGI(kTag,
             "auth runtime ready: admin=%s sessions=%u",
             auth_config.configured ? "configured" : "setup_required",
             static_cast<unsigned>(kAuthMaxSessions));
}

} // namespace

extern "C" void app_main(void)
{
    if (kWebLogSinkEnabled) {
        install_web_log_sink();
    }
    ESP_LOGI(kTag, "starting zigbee mirror P4 host");
    initialise_nvs();
    initialise_online_update_runtime();
    initialise_auth_runtime();
    const esp_err_t usb_err = initialise_p4_usb_runtime();
    if (usb_err != ESP_OK) {
        ESP_LOGE(kTag, "P4 USB runtime is not active: %s", esp_err_to_name(usb_err));
    }
    const esp_err_t h2_uart_err = initialise_h2_uart_runtime();
    if (h2_uart_err != ESP_OK) {
        ESP_LOGE(kTag, "H2 UART runtime is not active: %s", esp_err_to_name(h2_uart_err));
    }
    start_debug_heartbeat();
    smoke_test_core_logic();

    const esp_err_t eth_err = initialise_ethernet();
    if (eth_err != ESP_OK) {
        ESP_LOGE(kTag, "Ethernet is not running: %s", esp_err_to_name(eth_err));
    }
    initialise_mqtt_runtime();
    start_http_server_supervisor();

    schedule_h2_endpoint_startup_sync();
    start_h2_zigbee_command_bridge();
    start_ha_state_monitor();
    start_online_update_scheduler();
    confirm_running_p4_firmware();
    ESP_LOGI(kTag, "P4 web UI auth guard is active");
}

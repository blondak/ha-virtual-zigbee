#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "zigbee_mirror/mapping.h"

namespace zigbee_mirror {

namespace zcl {
constexpr uint16_t kHomeAutomationProfileId = 0x0104;

constexpr uint16_t kClusterBasic = 0x0000;
constexpr uint16_t kClusterPowerConfiguration = 0x0001;
constexpr uint16_t kClusterIdentify = 0x0003;
constexpr uint16_t kClusterGroups = 0x0004;
constexpr uint16_t kClusterScenes = 0x0005;
constexpr uint16_t kClusterOnOff = 0x0006;
constexpr uint16_t kClusterLevelControl = 0x0008;
constexpr uint16_t kClusterIlluminanceMeasurement = 0x0400;
constexpr uint16_t kClusterTemperatureMeasurement = 0x0402;
constexpr uint16_t kClusterRelativeHumidityMeasurement = 0x0405;
constexpr uint16_t kClusterIasZone = 0x0500;

constexpr uint16_t kDeviceMainsPowerOutlet = 0x0009;
constexpr uint16_t kDeviceOnOffLight = 0x0100;
constexpr uint16_t kDeviceDimmableLight = 0x0101;
constexpr uint16_t kDeviceTemperatureSensor = 0x0302;
constexpr uint16_t kDeviceIasZone = 0x0402;
} // namespace zcl

struct ZigbeeEndpointPlan {
    uint8_t endpoint_id = 0;
    uint16_t profile_id = zcl::kHomeAutomationProfileId;
    uint16_t device_id = 0;
    EntityDomain domain = EntityDomain::Unknown;
    SensorKind sensor_kind = SensorKind::Generic;
    std::vector<uint16_t> server_clusters;
};

bool make_zigbee_endpoint_plan(const Mapping &mapping, ZigbeeEndpointPlan *plan, std::string *error);
std::string describe_zigbee_endpoint_plan(const ZigbeeEndpointPlan &plan);

} // namespace zigbee_mirror

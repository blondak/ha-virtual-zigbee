#include "zigbee_mirror/zigbee_endpoint_plan.h"

#include <iomanip>
#include <sstream>
#include <utility>

namespace zigbee_mirror {
namespace {

std::vector<uint16_t> base_clusters()
{
    return {
        zcl::kClusterBasic,
        zcl::kClusterIdentify,
    };
}

void add_light_utility_clusters(std::vector<uint16_t> *clusters)
{
    clusters->push_back(zcl::kClusterGroups);
    clusters->push_back(zcl::kClusterScenes);
}

} // namespace

bool make_zigbee_endpoint_plan(const Mapping &mapping, ZigbeeEndpointPlan *plan, std::string *error)
{
    const std::string validation_error = validate_mapping(mapping);
    if (!validation_error.empty()) {
        if (error != nullptr) {
            *error = validation_error;
        }
        return false;
    }

    ZigbeeEndpointPlan result;
    result.endpoint_id = mapping.endpoint_id;
    result.domain = mapping.domain;
    result.sensor_kind = mapping.sensor_kind;
    result.server_clusters = base_clusters();

    switch (mapping.domain) {
    case EntityDomain::Switch:
        result.device_id = zcl::kDeviceMainsPowerOutlet;
        result.server_clusters.push_back(zcl::kClusterGroups);
        result.server_clusters.push_back(zcl::kClusterScenes);
        result.server_clusters.push_back(zcl::kClusterOnOff);
        break;
    case EntityDomain::Light:
        result.device_id = zcl::kDeviceDimmableLight;
        add_light_utility_clusters(&result.server_clusters);
        result.server_clusters.push_back(zcl::kClusterOnOff);
        result.server_clusters.push_back(zcl::kClusterLevelControl);
        break;
    case EntityDomain::BinarySensor:
        result.device_id = zcl::kDeviceIasZone;
        result.server_clusters.push_back(zcl::kClusterIasZone);
        break;
    case EntityDomain::Sensor:
        result.device_id = zcl::kDeviceTemperatureSensor;
        switch (mapping.sensor_kind) {
        case SensorKind::Temperature:
            result.server_clusters.push_back(zcl::kClusterTemperatureMeasurement);
            break;
        case SensorKind::Humidity:
            result.server_clusters.push_back(zcl::kClusterRelativeHumidityMeasurement);
            break;
        case SensorKind::Illuminance:
            result.server_clusters.push_back(zcl::kClusterIlluminanceMeasurement);
            break;
        case SensorKind::Battery:
            result.server_clusters.push_back(zcl::kClusterPowerConfiguration);
            break;
        case SensorKind::Generic:
            if (error != nullptr) {
                *error = "generic sensor requires a concrete Zigbee measurement kind";
            }
            return false;
        }
        break;
    case EntityDomain::Unknown:
        if (error != nullptr) {
            *error = "unknown domain";
        }
        return false;
    }

    if (plan != nullptr) {
        *plan = std::move(result);
    }
    if (error != nullptr) {
        error->clear();
    }
    return true;
}

std::string describe_zigbee_endpoint_plan(const ZigbeeEndpointPlan &plan)
{
    std::ostringstream out;
    out << "endpoint=" << static_cast<unsigned>(plan.endpoint_id)
        << " profile=0x" << std::hex << std::setw(4) << std::setfill('0') << plan.profile_id
        << " device=0x" << std::setw(4) << plan.device_id
        << " clusters=[";

    for (size_t i = 0; i < plan.server_clusters.size(); ++i) {
        if (i != 0) {
            out << ',';
        }
        out << "0x" << std::setw(4) << plan.server_clusters[i];
    }
    out << ']';
    return out.str();
}

} // namespace zigbee_mirror

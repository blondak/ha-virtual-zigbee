<script setup>
import { computed } from 'vue'
import { Activity, CircleAlert, CircleCheck, Power, PowerOff, RefreshCw, Waypoints } from '@lucide/vue'
import PageHeader from '../components/ui/PageHeader.vue'
import StatusSummaryCard from '../components/ui/StatusSummaryCard.vue'
import { useBridgeStatus } from '../composables/useBridgeStatus'
import { toneColor } from '../utils/vuetifyTone'

const props = defineProps({
  deviceStates: {
    type: Object,
    default: null,
  },
  config: {
    type: Object,
    default: null,
  },
  health: {
    type: Object,
    default: null,
  },
  h2Status: {
    type: Object,
    default: null,
  },
  h2Link: {
    type: Object,
    default: null,
  },
  loading: {
    type: Boolean,
    default: false,
  },
  error: {
    type: String,
    default: '',
  },
  commandPending: {
    type: Object,
    default: () => ({}),
  },
  commandError: {
    type: String,
    default: '',
  },
  commandMessage: {
    type: String,
    default: '',
  },
})

const emit = defineEmits({
  refresh: null,
  setState: (payload) => Boolean(payload?.entityId && payload?.state),
})

const devices = computed(() => (Array.isArray(props.deviceStates?.devices) ? props.deviceStates.devices : []))
const mappedCount = computed(() => props.deviceStates?.count ?? props.config?.config?.mappings?.length ?? 0)
const haConfigured = computed(() => Boolean(props.deviceStates?.haConfigured ?? props.config?.config?.ha?.tokenConfigured))
const availableCount = computed(() => devices.value.filter((device) => device.available).length)
const unavailableCount = computed(() => Math.max(devices.value.length - availableCount.value, 0))
const listSubtitle = computed(() => {
  if (devices.value.length === 0) {
    return 'No runtime rows loaded'
  }
  return `${devices.value.length} runtime ${devices.value.length === 1 ? 'row' : 'rows'} from Home Assistant`
})

const { statusItems: bridgeStatusItems } = useBridgeStatus(props)
const summaryItems = computed(() => [
  ...bridgeStatusItems.value.filter((item) => ['ha', 'h2', 'zigbee'].includes(item.id)),
  {
    id: 'mapped',
    label: 'Mapped devices',
    value: String(mappedCount.value),
    detail: `${devices.value.length} loaded`,
    tone: mappedCount.value > 0 ? 'success' : 'warning',
    status: mappedCount.value > 0 ? 'Mapped' : 'Empty',
    icon: Waypoints,
    progress: mappedCount.value > 0 ? 100 : 34,
  },
  {
    id: 'available',
    label: 'Available',
    value: `${availableCount.value}/${mappedCount.value || devices.value.length || 0}`,
    detail: unavailableCount.value > 0 ? `${unavailableCount.value} unavailable` : 'all loaded devices',
    tone: availableCount.value > 0 ? 'success' : mappedCount.value > 0 ? 'warning' : 'neutral',
    status: availableCount.value > 0 ? 'Online' : 'Waiting',
    icon: Activity,
    progress: mappedCount.value > 0 ? Math.round((availableCount.value / mappedCount.value) * 100) : devices.value.length > 0 ? 100 : 38,
  },
])

function stateLabel(device) {
  if (!device?.ha?.ok) {
    return 'unknown'
  }
  if (!device.available) {
    return device.state || 'unavailable'
  }
  if (device.on === true) {
    return 'on'
  }
  if (device.on === false) {
    return 'off'
  }
  return device.state || 'available'
}

function stateTone(device) {
  if (!device?.ha?.ok || !device.available) {
    return 'warning'
  }
  return device.on === true ? 'success' : 'neutral'
}

function stateIcon(device) {
  return stateTone(device) === 'success' ? CircleCheck : CircleAlert
}

function deviceTypeLabel(device) {
  return device?.domain ? `${device.domain} entity` : 'Home Assistant entity'
}

function availabilityLabel(device) {
  if (!device?.ha?.ok) {
    return device?.ha?.err ? `HA error: ${device.ha.err}` : 'HA state unknown'
  }
  return device.available ? 'Available for mirroring' : 'Unavailable in Home Assistant'
}

function zigbeeValueLabel(device) {
  if (device?.on === true) {
    return 'on'
  }
  if (device?.on === false) {
    return 'off'
  }
  return '-'
}

function deviceDetailItems(device) {
  return [
    { label: 'HA state', value: device.state ?? '-' },
    { label: 'Zigbee value', value: zigbeeValueLabel(device) },
    { label: 'Capability', value: device.controllable ? 'control' : 'read only' },
    { label: 'HA result', value: device.ha?.ok ? 'ok' : device.ha?.err ?? 'unknown' },
  ]
}

function deviceProgress(device) {
  if (!device?.ha?.ok || !device.available) {
    return 36
  }
  if (device.on === true || device.on === false) {
    return 100
  }
  return 72
}

function commandBusy(device) {
  return Boolean(props.commandPending?.[device.entityId])
}

function canSendCommand(device, targetState) {
  if (!device?.controllable || !haConfigured.value || commandBusy(device)) {
    return false
  }
  if (targetState === 'on') {
    return device.on !== true
  }
  return device.on !== false
}

function sendState(device, state) {
  if (!canSendCommand(device, state)) {
    return
  }
  emit('setState', {
    entityId: device.entityId,
    state,
  })
}

function toneCssColor(tone) {
  return `rgb(var(--v-theme-${toneColor(tone)}))`
}
</script>

<template>
  <div class="page-stack">
    <PageHeader title="Devices" subtitle="Runtime state for mapped Home Assistant entities">
      <template #actions>
        <v-btn variant="outlined" size="small" :disabled="loading" :loading="loading" @click="$emit('refresh')">
          <template #prepend>
            <RefreshCw :size="16" :class="{ 'is-spinning': loading }" />
          </template>
          Refresh
        </v-btn>
      </template>
    </PageHeader>

    <div v-if="loading && !deviceStates" class="state-block state-block--loading" role="status" aria-live="polite">
      <v-progress-circular color="primary" indeterminate size="22" width="3" aria-hidden="true" />
      <span>Loading device states</span>
    </div>
    <v-alert v-if="error" title="Device state load failed" :text="error" type="error" role="alert" />
    <v-alert v-if="commandError" title="Device command failed" :text="commandError" type="error" role="alert" />
    <v-alert v-if="commandMessage" :text="commandMessage" type="success" role="status" />

    <v-row dense tag="section" aria-label="Device summary">
      <v-col v-for="item in summaryItems" :key="item.id" cols="12" sm="6" lg="3">
        <StatusSummaryCard :item="item" />
      </v-col>
    </v-row>

    <v-card class="panel-card devices-panel">
      <v-card-item>
        <template #prepend>
          <v-avatar color="primary" variant="tonal" size="42">
            <Activity :size="22" />
          </v-avatar>
        </template>
        <v-card-title>Mapped Device States</v-card-title>
        <v-card-subtitle>{{ listSubtitle }}</v-card-subtitle>
        <template #append>
          <v-chip size="small" :color="loading ? 'secondary' : 'success'" variant="tonal">
            {{ loading ? 'Refreshing' : 'Live state' }}
          </v-chip>
        </template>
      </v-card-item>
      <v-card-text>
        <v-alert
          v-if="!loading && devices.length === 0"
          type="info"
          title="No mapped devices"
          text="Add mappings before device state can be shown here."
        />

        <div v-else class="device-state-list">
          <article
            v-for="device in devices"
            :key="device.entityId"
            class="device-state-row device-state-card"
            :style="{
              '--device-status-color': toneCssColor(stateTone(device)),
              '--device-progress': `${deviceProgress(device)}%`,
            }"
          >
            <div class="device-state-card__header">
              <div class="device-state-card__identity">
                <div class="device-state-card__eyebrow">
                  <v-chip size="x-small" color="secondary" variant="tonal">Endpoint {{ device.endpointId }}</v-chip>
                  <span>{{ deviceTypeLabel(device) }}</span>
                </div>
                <strong>{{ device.name || device.entityId }}</strong>
                <p>{{ device.entityId }}</p>
              </div>

              <div class="device-state-card__state">
                <component :is="stateIcon(device)" :size="22" aria-hidden="true" />
                <v-chip size="small" :color="toneColor(stateTone(device))">{{ stateLabel(device) }}</v-chip>
              </div>
            </div>

            <div class="device-state-card__bar" aria-hidden="true">
              <span></span>
            </div>

            <div class="device-state-row__details">
              <div v-for="item in deviceDetailItems(device)" :key="item.label">
                <span>{{ item.label }}</span>
                <strong>{{ item.value }}</strong>
              </div>
            </div>

            <div class="device-state-card__footer">
              <span class="device-state-card__availability">{{ availabilityLabel(device) }}</span>

              <div class="device-state-row__actions">
                <template v-if="device.controllable">
                  <v-btn
                    color="primary"
                    variant="flat"
                    size="small"
                    :aria-label="`Turn on ${device.name || device.entityId}`"
                    :disabled="!canSendCommand(device, 'on')"
                    :loading="commandBusy(device)"
                    @click="sendState(device, 'on')"
                  >
                    <template #prepend>
                      <Power :size="16" />
                    </template>
                    On
                  </v-btn>
                  <v-btn
                    variant="outlined"
                    size="small"
                    :aria-label="`Turn off ${device.name || device.entityId}`"
                    :disabled="!canSendCommand(device, 'off')"
                    :loading="commandBusy(device)"
                    @click="sendState(device, 'off')"
                  >
                    <template #prepend>
                      <PowerOff :size="16" />
                    </template>
                    Off
                  </v-btn>
                </template>
                <v-chip v-else size="small" color="secondary" variant="tonal">read only</v-chip>
              </div>
            </div>

            <p v-if="device.ha?.message && !device.ha.ok" class="device-state-row__message">
              {{ device.ha.message }}
            </p>
          </article>
        </div>
      </v-card-text>
    </v-card>
  </div>
</template>

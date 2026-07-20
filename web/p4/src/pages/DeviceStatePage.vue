<script setup>
import { computed } from 'vue'
import { Power, PowerOff, RefreshCw } from '@lucide/vue'
import PageHeader from '../components/ui/PageHeader.vue'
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
const controllableCount = computed(() => props.deviceStates?.controllableCount ?? devices.value.filter((device) => device.controllable).length)
const availableCount = computed(() => devices.value.filter((device) => device.available).length)
const h2Online = computed(() => Boolean(props.h2Status?.reachable))
const zigbeeJoined = computed(() => Boolean(props.h2Status?.zigbee?.joined))

const summaryItems = computed(() => [
  {
    label: 'Home Assistant',
    value: haConfigured.value ? 'Configured' : 'Missing',
    detail: props.health?.ha ?? 'state API',
    tone: haConfigured.value ? 'success' : 'warning',
  },
  {
    label: 'Mapped devices',
    value: String(mappedCount.value),
    detail: `${availableCount.value} available`,
    tone: mappedCount.value > 0 ? 'success' : 'warning',
  },
  {
    label: 'Controls',
    value: String(controllableCount.value),
    detail: 'switch and light',
    tone: controllableCount.value > 0 ? 'success' : 'neutral',
  },
  {
    label: 'H2 / Zigbee',
    value: h2Online.value ? 'Online' : 'Offline',
    detail: zigbeeJoined.value ? 'joined' : props.h2Status?.message ?? 'not joined',
    tone: h2Online.value && zigbeeJoined.value ? 'success' : 'warning',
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

    <v-row dense tag="section" class="device-summary-grid" aria-label="Device summary">
      <v-col v-for="item in summaryItems" :key="item.label" cols="12" sm="6" lg="3">
        <v-card tag="article" class="summary-tile" variant="flat">
          <span>{{ item.label }}</span>
          <strong>{{ item.value }}</strong>
          <small>{{ item.detail }}</small>
          <v-chip size="small" :color="toneColor(item.tone)">{{ item.tone }}</v-chip>
        </v-card>
      </v-col>
    </v-row>

    <v-card class="panel-card" variant="flat">
      <v-card-item>
        <v-card-title>Mapped Device States</v-card-title>
      </v-card-item>
      <v-card-text>
      <v-alert
        v-if="!loading && devices.length === 0"
        type="info"
       
        title="No mapped devices"
        text="Add mappings before device state can be shown here."
      />

      <div v-else class="device-state-list">
        <article v-for="device in devices" :key="device.entityId" class="device-state-row">
          <div class="device-state-row__main">
            <div>
              <span>Endpoint {{ device.endpointId }} / {{ device.domain }}</span>
              <strong>{{ device.name || device.entityId }}</strong>
              <p>{{ device.entityId }}</p>
            </div>
            <v-chip size="small" :color="toneColor(stateTone(device))">{{ stateLabel(device) }}</v-chip>
          </div>

          <div class="device-state-row__details">
            <div>
              <span>HA state</span>
              <strong>{{ device.state ?? '-' }}</strong>
            </div>
            <div>
              <span>Zigbee value</span>
              <strong>{{ device.on === true ? 'on' : device.on === false ? 'off' : '-' }}</strong>
            </div>
            <div>
              <span>Capability</span>
              <strong>{{ device.controllable ? 'control' : 'read only' }}</strong>
            </div>
            <div>
              <span>HA result</span>
              <strong>{{ device.ha?.ok ? 'ok' : device.ha?.err ?? 'unknown' }}</strong>
            </div>
          </div>

          <div class="device-state-row__actions">
            <template v-if="device.controllable">
              <v-btn
                color="primary"
                variant="flat"
                size="small"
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
            <v-chip v-else size="small" color="secondary">read only</v-chip>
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

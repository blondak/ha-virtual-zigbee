<script setup>
import { computed, ref } from 'vue'
import { useI18n } from 'vue-i18n'
import { Activity, CircleAlert, CircleCheck, Power, PowerOff } from '@lucide/vue'
import BridgeStatusList from '../components/ui/BridgeStatusList.vue'
import PageHeader from '../components/ui/PageHeader.vue'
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
})

const emit = defineEmits({
  navigate: (id) => typeof id === 'string' && id.length > 0,
  refresh: null,
  setState: (payload) => Boolean(payload?.entityId && payload?.state),
})

const { t } = useI18n({ useScope: 'global' })
const expandedDevice = ref(null)
const devices = computed(() => (Array.isArray(props.deviceStates?.devices) ? props.deviceStates.devices : []))
const mappedCount = computed(() => props.deviceStates?.count ?? props.config?.config?.mappings?.length ?? 0)
const haConfigured = computed(() => Boolean(props.deviceStates?.haConfigured ?? props.config?.config?.ha?.tokenConfigured))
const availableCount = computed(() => devices.value.filter((device) => device.available).length)
const unavailableCount = computed(() => Math.max(devices.value.length - availableCount.value, 0))
const sortedDevices = computed(() => [...devices.value].sort((left, right) => {
  const attentionDifference = attentionRank(left) - attentionRank(right)
  if (attentionDifference !== 0) {
    return attentionDifference
  }
  return String(left.name || left.entityId).localeCompare(String(right.name || right.entityId))
}))
const listSubtitle = computed(() => {
  if (devices.value.length === 0) {
    return t('devices.list.noRows')
  }
  if (unavailableCount.value > 0) {
    return t('devices.list.summaryAttention', {
      available: availableCount.value,
      count: devices.value.length,
      unavailable: unavailableCount.value,
    })
  }
  return t('devices.list.summary', { available: availableCount.value, count: devices.value.length })
})

const { statusItems: bridgeStatusItems } = useBridgeStatus(props)
const deviceBridgeStatusItems = computed(() => bridgeStatusItems.value.filter((item) => ['ha', 'h2', 'zigbee'].includes(item.id)))

function attentionRank(device) {
  if (!device?.ha?.ok) {
    return 0
  }
  if (!device.available) {
    return 1
  }
  if (device.zigbee?.reported && (device.zigbee.stale || device.zigbee.synchronized === false)) {
    return 2
  }
  return 3
}

function stateLabel(device) {
  if (!device?.ha?.ok) {
    return t('devices.state.unknown')
  }
  if (!device.available) {
    return device.state || t('devices.state.unavailable')
  }
  if (device.on === true) {
    return t('devices.state.on')
  }
  if (device.on === false) {
    return t('devices.state.off')
  }
  return device.state || t('devices.state.available')
}

function stateTone(device) {
  if (!device?.ha?.ok || !device.available) {
    return 'warning'
  }
  return device.on === true ? 'success' : 'neutral'
}

function stateIcon(device) {
  return device?.ha?.ok && device.available ? CircleCheck : CircleAlert
}

function deviceTypeLabel(device) {
  return t(`devices.domains.${device?.domain}`, t('devices.domains.entity'))
}

function availabilityLabel(device) {
  if (!device?.ha?.ok) {
    return device?.ha?.err ? t('devices.availability.haError') : t('devices.availability.unknown')
  }
  return device.available ? t('devices.availability.available') : t('devices.availability.unavailable')
}

function h2StateLabel(device) {
  if (!device?.zigbee?.supported) {
    return t('devices.zigbee.notSupported')
  }
  if (!device.zigbee.reported) {
    return t('devices.zigbee.notReported')
  }
  return device.zigbee.on ? t('devices.state.on') : t('devices.state.off')
}

function h2ReportAgeLabel(device) {
  if (!device?.zigbee?.reported || !Number.isFinite(Number(device.zigbee.ageMs))) {
    return '-'
  }
  const seconds = Math.max(0, Math.floor(Number(device.zigbee.ageMs) / 1000))
  if (seconds < 2) {
    return t('devices.zigbee.justNow')
  }
  if (seconds < 60) {
    return t('devices.zigbee.secondsAgo', { count: seconds })
  }
  return t('devices.zigbee.minutesAgo', { count: Math.floor(seconds / 60) })
}

function h2SynchronizationLabel(device) {
  if (!device?.zigbee?.supported) {
    return t('devices.zigbee.notSupported')
  }
  if (!device.zigbee.reported) {
    return t('devices.zigbee.notReported')
  }
  if (device.zigbee.stale) {
    return t('devices.zigbee.stale')
  }
  if (device.zigbee.synchronized === true) {
    return t('devices.zigbee.inSync')
  }
  if (device.zigbee.synchronized === false) {
    return t('devices.zigbee.outOfSync')
  }
  return t('devices.state.unknown')
}

function deviceDetailItems(device) {
  const items = [
    { label: t('devices.details.entityId'), value: device.entityId ?? '-' },
    { label: t('devices.details.endpoint'), value: device.endpointId ?? '-' },
    { label: t('devices.details.capability'), value: device.controllable ? t('devices.details.control') : t('devices.details.readOnly') },
    { label: t('devices.details.haResult'), value: device.ha?.ok ? t('devices.details.ok') : device.ha?.err ?? t('devices.state.unknown') },
  ]
  if (device.zigbee?.supported) {
    items.push(
      { label: t('devices.zigbee.reportedState'), value: h2StateLabel(device) },
      { label: t('devices.zigbee.lastReport'), value: h2ReportAgeLabel(device) },
      { label: t('devices.zigbee.synchronization'), value: h2SynchronizationLabel(device) },
    )
  }
  return items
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
  <div class="d-flex flex-column ga-6">
    <PageHeader :title="t('devices.title')" :subtitle="t('devices.subtitle')" />

    <v-alert v-if="error" :title="t('devices.errors.loadTitle')" :text="error" type="error" variant="tonal" role="alert">
      <template #append>
        <v-btn variant="text" :loading="loading" :disabled="loading" @click="$emit('refresh')">
          {{ t('devices.actions.retry') }}
        </v-btn>
      </template>
    </v-alert>
    <v-alert
      v-if="commandError"
      :title="t('devices.errors.commandTitle')"
      :text="commandError"
      type="error"
      variant="tonal"
      role="alert"
    />

    <v-card>
      <v-card-item>
        <v-card-title>{{ t('devices.bridgeStatus') }}</v-card-title>
      </v-card-item>
      <BridgeStatusList :items="deviceBridgeStatusItems" :aria-label="t('devices.bridgeStatus')" />
    </v-card>

    <v-card>
      <v-card-item>
        <template #prepend>
          <v-avatar color="primary" variant="tonal" size="42">
            <Activity :size="22" />
          </v-avatar>
        </template>
        <v-card-title>{{ t('devices.list.title') }}</v-card-title>
        <v-card-subtitle>{{ listSubtitle }}</v-card-subtitle>
        <template #append>
          <v-chip size="small" variant="tonal">
            {{ t('devices.list.mapped', { count: mappedCount }) }}
          </v-chip>
        </template>
      </v-card-item>

      <v-card-text class="pt-0">
        <v-skeleton-loader
          v-if="loading && !deviceStates"
          type="list-item-avatar-two-line@3"
          :aria-label="t('devices.loading')"
        />

        <v-empty-state
          v-else-if="devices.length === 0"
          :title="t('devices.empty.title')"
          :text="mappedCount === 0 ? t('devices.empty.noMappings') : t('devices.empty.noStates')"
        >
          <template #actions>
            <v-btn v-if="mappedCount === 0" color="primary" variant="flat" @click="$emit('navigate', 'mappings')">
              {{ t('devices.actions.openMappings') }}
            </v-btn>
            <v-btn v-else variant="outlined" :loading="loading" :disabled="loading" @click="$emit('refresh')">
              {{ t('devices.actions.retry') }}
            </v-btn>
          </template>
        </v-empty-state>

        <v-expansion-panels v-else v-model="expandedDevice" variant="accordion">
          <v-expansion-panel v-for="device in sortedDevices" :key="device.entityId" :value="device.entityId">
            <v-expansion-panel-title>
              <v-list-item
                class="pa-0 flex-grow-1"
                :title="device.name || device.entityId"
                :subtitle="`${deviceTypeLabel(device)} · ${availabilityLabel(device)}`"
              >
                <template #prepend>
                  <v-avatar :color="toneColor(stateTone(device))" variant="tonal" size="36">
                    <component :is="stateIcon(device)" :size="19" aria-hidden="true" />
                  </v-avatar>
                </template>
                <template #append>
                  <v-chip :color="toneColor(stateTone(device))" size="small" variant="tonal">
                    {{ stateLabel(device) }}
                  </v-chip>
                </template>
              </v-list-item>
            </v-expansion-panel-title>

            <v-expansion-panel-text>
              <v-list density="compact" lines="two">
                <v-list-item v-for="item in deviceDetailItems(device)" :key="item.label" :title="item.label" :subtitle="String(item.value)" />
              </v-list>

              <v-alert
                v-if="device.ha?.message && !device.ha.ok"
                class="mt-3"
                type="warning"
                variant="tonal"
                :text="device.ha.message"
              />

              <v-divider class="my-4" />
              <div class="d-flex flex-wrap align-center ga-3">
                <div class="mr-auto">
                  <div class="text-subtitle-2">{{ t('devices.control.title') }}</div>
                  <div class="text-body-2 text-medium-emphasis">{{ t('devices.control.homeAssistant') }}</div>
                </div>

                <template v-if="device.controllable">
                  <v-progress-circular
                    v-if="commandBusy(device)"
                    color="primary"
                    indeterminate
                    size="22"
                    width="3"
                    :aria-label="t('devices.control.sending')"
                  />
                  <v-btn
                    variant="outlined"
                    size="small"
                    :aria-label="t('devices.control.turnOn', { name: device.name || device.entityId })"
                    :disabled="!canSendCommand(device, 'on')"
                    @click="sendState(device, 'on')"
                  >
                    <template #prepend>
                      <Power :size="16" />
                    </template>
                    {{ t('devices.control.on') }}
                  </v-btn>
                  <v-btn
                    variant="outlined"
                    size="small"
                    :aria-label="t('devices.control.turnOff', { name: device.name || device.entityId })"
                    :disabled="!canSendCommand(device, 'off')"
                    @click="sendState(device, 'off')"
                  >
                    <template #prepend>
                      <PowerOff :size="16" />
                    </template>
                    {{ t('devices.control.off') }}
                  </v-btn>
                </template>
                <v-chip v-else size="small" variant="tonal">{{ t('devices.details.readOnly') }}</v-chip>
              </div>
            </v-expansion-panel-text>
          </v-expansion-panel>
        </v-expansion-panels>
      </v-card-text>
    </v-card>
  </div>
</template>

<script setup>
import { computed, onBeforeUnmount, onMounted, ref } from 'vue'
import { Download, Maximize2, Minimize2, RefreshCw } from '@lucide/vue'
import JsonBlock from '../components/ui/JsonBlock.vue'
import PageHeader from '../components/ui/PageHeader.vue'

const props = defineProps({
  health: {
    type: Object,
    default: null,
  },
  config: {
    type: Object,
    default: null,
  },
  ota: {
    type: Object,
    default: null,
  },
  h2Link: {
    type: Object,
    default: null,
  },
  h2Status: {
    type: Object,
    default: null,
  },
  networkStatus: {
    type: Object,
    default: null,
  },
  usbDevices: {
    type: Object,
    default: null,
  },
  p4Logs: {
    type: Object,
    default: null,
  },
  loading: {
    type: Boolean,
    default: false,
  },
  h2StatusError: {
    type: String,
    default: '',
  },
  networkStatusError: {
    type: String,
    default: '',
  },
  networkStatusLoading: {
    type: Boolean,
    default: false,
  },
  usbDevicesError: {
    type: String,
    default: '',
  },
  p4LogsError: {
    type: String,
    default: '',
  },
  p4LogsLoading: {
    type: Boolean,
    default: false,
  },
  p4LogsStreaming: {
    type: Boolean,
    default: false,
  },
  p4LogsReloadIntervalMs: {
    type: Number,
    default: 0,
  },
  p4LogsReloadIntervalOptions: {
    type: Array,
    default: () => [],
  },
})

defineEmits(['refresh', 'refreshLogs', 'setLogsReloadInterval'])

const p4ConsoleMaximized = ref(false)

const payloads = computed(() => [
  { title: 'Health', value: props.health },
  { title: 'Configuration', value: props.config },
  { title: 'OTA', value: props.ota },
  { title: 'H2 Link', value: props.h2Link },
  { title: 'H2 Runtime', value: props.h2Status },
  { title: 'Network', value: props.networkStatus },
  { title: 'USB Devices', value: props.usbDevices },
  { title: 'P4 Logs', value: props.p4Logs },
])

const logEntries = computed(() => (Array.isArray(props.p4Logs?.entries) ? props.p4Logs.entries : []))
const p4LogsSubtitle = computed(() => {
  let state = props.p4LogsStreaming ? 'streaming' : 'reconnecting'
  if (props.p4Logs?.sinkEnabled === false) {
    state = 'sink disabled'
  } else if (props.p4Logs?.sinkInstalled === false) {
    state = 'sink not installed'
  }
  return `${state} / ${props.p4Logs?.count ?? 0} entries / last sequence ${props.p4Logs?.lastSequence ?? 0}`
})
const logText = computed(() => {
  if (logEntries.value.length === 0) {
    return 'No log entries'
  }
  return logEntries.value
    .map((entry) => `${formatUptime(entry.uptimeMs)} #${entry.sequence} ${entry.line}`)
    .join('\n')
})

function displayValue(value) {
  return value || 'not reported'
}

function formatUptime(ms) {
  const totalSeconds = Math.floor((Number(ms) || 0) / 1000)
  const hours = Math.floor(totalSeconds / 3600)
  const minutes = Math.floor((totalSeconds % 3600) / 60)
  const seconds = totalSeconds % 60
  if (hours > 0) {
    return `${hours}h ${String(minutes).padStart(2, '0')}m ${String(seconds).padStart(2, '0')}s`
  }
  return `${minutes}m ${String(seconds).padStart(2, '0')}s`
}

function downloadSnapshot() {
  const snapshot = {
    capturedAt: new Date().toISOString(),
    health: props.health,
    config: props.config,
    ota: props.ota,
    h2Link: props.h2Link,
    h2Status: props.h2Status,
    networkStatus: props.networkStatus,
    usbDevices: props.usbDevices,
    p4Logs: props.p4Logs,
    errors: {
      h2Status: props.h2StatusError || null,
      networkStatus: props.networkStatusError || null,
      usbDevices: props.usbDevicesError || null,
      p4Logs: props.p4LogsError || null,
    },
  }
  const blob = new Blob([JSON.stringify(snapshot, null, 2)], { type: 'application/json' })
  const url = URL.createObjectURL(blob)
  const anchor = document.createElement('a')
  anchor.href = url
  anchor.download = `zigbee-mirror-diagnostics-${Date.now()}.json`
  anchor.click()
  URL.revokeObjectURL(url)
}

function toggleP4ConsoleMaximized() {
  p4ConsoleMaximized.value = !p4ConsoleMaximized.value
}

function handleKeydown(event) {
  if (event.key === 'Escape' && p4ConsoleMaximized.value) {
    p4ConsoleMaximized.value = false
  }
}

onMounted(() => {
  window.addEventListener('keydown', handleKeydown)
})

onBeforeUnmount(() => {
  window.removeEventListener('keydown', handleKeydown)
})
</script>

<template>
  <div class="page-stack">
    <PageHeader title="Diagnostics" subtitle="Raw runtime payloads and support snapshot">
      <template #actions>
        <v-btn variant="outlined" size="small" :disabled="loading" :loading="loading" @click="$emit('refresh')">
          <template #prepend>
            <RefreshCw :size="16" :class="{ 'is-spinning': loading }" />
          </template>
          Refresh
        </v-btn>
        <v-btn color="primary" variant="flat" size="small" @click="downloadSnapshot">
          <template #prepend>
            <Download :size="16" />
          </template>
          Snapshot
        </v-btn>
      </template>
    </PageHeader>

    <v-row v-if="h2StatusError || networkStatusError || usbDevicesError || p4LogsError" dense>
      <v-col v-if="h2StatusError" cols="12" md="6">
        <v-alert title="H2 status failed" :text="h2StatusError" type="error" role="alert" />
      </v-col>
      <v-col v-if="networkStatusError" cols="12" md="6">
        <v-alert title="Network status failed" :text="networkStatusError" type="error" role="alert" />
      </v-col>
      <v-col v-if="usbDevicesError" cols="12" md="6">
        <v-alert title="USB scan failed" :text="usbDevicesError" type="error" role="alert" />
      </v-col>
      <v-col v-if="p4LogsError" cols="12" md="6">
        <v-alert title="P4 logs failed" :text="p4LogsError" type="error" role="alert" />
      </v-col>
    </v-row>

    <v-card class="panel-card" variant="flat">
      <v-card-item>
        <v-card-title>Network</v-card-title>
      </v-card-item>
      <v-card-text>
      <div class="detail-grid">
        <div>
          <span>Interface</span>
          <strong>{{ displayValue(networkStatus?.interface?.name) }}</strong>
        </div>
        <div>
          <span>Hostname</span>
          <strong>{{ displayValue(networkStatus?.interface?.hostname) }}</strong>
        </div>
        <div>
          <span>Link</span>
          <strong>{{ networkStatus?.ethernet?.linkUp === true ? 'up' : networkStatus?.ethernet?.linkUp === false ? 'down' : 'not reported' }}</strong>
        </div>
        <div>
          <span>MAC</span>
          <strong>{{ displayValue(networkStatus?.ethernet?.mac) }}</strong>
        </div>
        <div>
          <span>IPv4</span>
          <strong>{{ displayValue(networkStatus?.ipv4?.address) }}</strong>
        </div>
        <div>
          <span>Gateway</span>
          <strong>{{ displayValue(networkStatus?.ipv4?.gateway) }}</strong>
        </div>
        <div>
          <span>Netmask</span>
          <strong>{{ displayValue(networkStatus?.ipv4?.netmask) }}</strong>
        </div>
        <div>
          <span>DNS main</span>
          <strong>{{ displayValue(networkStatus?.dns?.main) }}</strong>
        </div>
        <div>
          <span>DNS backup</span>
          <strong>{{ displayValue(networkStatus?.dns?.backup) }}</strong>
        </div>
        <div>
          <span>DNS fallback</span>
          <strong>{{ displayValue(networkStatus?.dns?.fallback) }}</strong>
        </div>
      </div>
      </v-card-text>
    </v-card>

    <v-card
      class="panel-card web-console-card"
      variant="flat"
      :class="{ 'web-console-card--maximized': p4ConsoleMaximized }"
    >
      <v-card-item>
        <v-card-title>P4 Web Console</v-card-title>
        <v-card-subtitle>{{ p4LogsSubtitle }}</v-card-subtitle>
        <template #append>
          <div class="button-row">
          <v-select
            label="Auto reload"
            :model-value="p4LogsReloadIntervalMs"
            :items="p4LogsReloadIntervalOptions"
            item-title="label"
            item-value="value"
            density="compact"
            hide-details
            class="compact-v-select"
            @update:model-value="$emit('setLogsReloadInterval', $event)"
          />
          <v-btn
            variant="outlined"
            icon
            :aria-label="p4ConsoleMaximized ? 'Restore console' : 'Maximize console'"
            :title="p4ConsoleMaximized ? 'Restore console' : 'Maximize console'"
            :aria-pressed="p4ConsoleMaximized ? 'true' : 'false'"
            @click="toggleP4ConsoleMaximized"
          >
            <Minimize2 v-if="p4ConsoleMaximized" :size="16" />
            <Maximize2 v-else :size="16" />
          </v-btn>
          <v-btn variant="outlined" size="small" :disabled="p4LogsLoading" :loading="p4LogsLoading" @click="$emit('refreshLogs')">
            <template #prepend>
            <RefreshCw :size="16" :class="{ 'is-spinning': p4LogsLoading }" />
            </template>
            Logs
          </v-btn>
          </div>
        </template>
      </v-card-item>

      <v-card-text>
      <pre class="web-console-output">{{ logText }}</pre>
      </v-card-text>
    </v-card>

    <v-row dense>
      <v-col v-for="payload in payloads" :key="payload.title" cols="12" md="6">
        <v-card class="panel-card" variant="flat">
          <v-card-item>
            <v-card-title>{{ payload.title }}</v-card-title>
          </v-card-item>
          <v-card-text>
            <JsonBlock :value="payload.value" empty-text="No payload" />
          </v-card-text>
        </v-card>
      </v-col>
    </v-row>
  </div>
</template>

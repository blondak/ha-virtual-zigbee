<script setup>
import { computed, onBeforeUnmount, onMounted, ref } from 'vue'
import { Download, Maximize2, Minimize2, RefreshCw } from '@lucide/vue'
import BaseButton from '../components/ui/BaseButton.vue'
import BaseCard from '../components/ui/BaseCard.vue'
import ErrorState from '../components/ui/ErrorState.vue'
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
        <BaseButton variant="secondary" size="sm" :disabled="loading" :loading="loading" @click="$emit('refresh')">
          <template #icon>
            <RefreshCw :size="16" :class="{ 'is-spinning': loading }" />
          </template>
          Refresh
        </BaseButton>
        <BaseButton variant="primary" size="sm" @click="downloadSnapshot">
          <template #icon>
            <Download :size="16" />
          </template>
          Snapshot
        </BaseButton>
      </template>
    </PageHeader>

    <div class="content-grid">
      <ErrorState v-if="h2StatusError" title="H2 status failed" :message="h2StatusError" />
      <ErrorState v-if="networkStatusError" title="Network status failed" :message="networkStatusError" />
      <ErrorState v-if="usbDevicesError" title="USB scan failed" :message="usbDevicesError" />
      <ErrorState v-if="p4LogsError" title="P4 logs failed" :message="p4LogsError" />
    </div>

    <BaseCard title="Network">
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
    </BaseCard>

    <BaseCard
      title="P4 Web Console"
      :subtitle="p4LogsSubtitle"
      class="web-console-card"
      :class="{ 'web-console-card--maximized': p4ConsoleMaximized }"
    >
      <template #actions>
        <label class="compact-select">
          <span>Auto reload</span>
          <select
            :value="p4LogsReloadIntervalMs"
            @change="$emit('setLogsReloadInterval', $event.target.value)"
          >
            <option
              v-for="option in p4LogsReloadIntervalOptions"
              :key="option.value"
              :value="option.value"
            >
              {{ option.label }}
            </option>
          </select>
        </label>
        <BaseButton
          variant="secondary"
          size="icon"
          :aria-label="p4ConsoleMaximized ? 'Restore console' : 'Maximize console'"
          :title="p4ConsoleMaximized ? 'Restore console' : 'Maximize console'"
          :aria-pressed="p4ConsoleMaximized ? 'true' : 'false'"
          @click="toggleP4ConsoleMaximized"
        >
          <template #icon>
            <Minimize2 v-if="p4ConsoleMaximized" :size="16" />
            <Maximize2 v-else :size="16" />
          </template>
        </BaseButton>
        <BaseButton
          variant="secondary"
          size="sm"
          :disabled="p4LogsLoading"
          :loading="p4LogsLoading"
          @click="$emit('refreshLogs')"
        >
          <template #icon>
            <RefreshCw :size="16" :class="{ 'is-spinning': p4LogsLoading }" />
          </template>
          Logs
        </BaseButton>
      </template>

      <pre class="web-console-output">{{ logText }}</pre>
    </BaseCard>

    <div class="diagnostics-grid">
      <BaseCard v-for="payload in payloads" :key="payload.title" :title="payload.title">
        <JsonBlock :value="payload.value" empty-text="No payload" />
      </BaseCard>
    </div>
  </div>
</template>

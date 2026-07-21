<script setup>
import { computed, ref } from 'vue'
import { useI18n } from 'vue-i18n'
import { Download, Maximize2, RefreshCw, Terminal, X } from '@lucide/vue'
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
  mqtt: {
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
  mqttError: {
    type: String,
    default: '',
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
})

defineEmits(['refresh', 'refreshLogs'])

const { t } = useI18n({ useScope: 'global' })
const activeTab = ref('console')
const rawPanels = ref([])
const consoleDialogOpen = ref(false)

const payloads = computed(() => [
  { id: 'health', title: t('diagnostics.payloads.health'), value: props.health },
  { id: 'configuration', title: t('diagnostics.payloads.configuration'), value: props.config },
  { id: 'ota', title: t('diagnostics.payloads.ota'), value: props.ota },
  { id: 'h2-link', title: t('diagnostics.payloads.h2Link'), value: props.h2Link },
  { id: 'h2-runtime', title: t('diagnostics.payloads.h2Runtime'), value: props.h2Status },
  { id: 'network', title: t('diagnostics.payloads.network'), value: props.networkStatus },
  { id: 'mqtt', title: t('diagnostics.payloads.mqtt'), value: props.mqtt },
  { id: 'usb', title: t('diagnostics.payloads.usb'), value: props.usbDevices },
  { id: 'logs', title: t('diagnostics.payloads.logs'), value: props.p4Logs },
])
const errors = computed(() => [
  { id: 'h2', title: t('diagnostics.errors.h2'), text: props.h2StatusError },
  { id: 'network', title: t('diagnostics.errors.network'), text: props.networkStatusError },
  { id: 'mqtt', title: t('diagnostics.errors.mqtt'), text: props.mqttError },
  { id: 'usb', title: t('diagnostics.errors.usb'), text: props.usbDevicesError },
  { id: 'logs', title: t('diagnostics.errors.logs'), text: props.p4LogsError },
].filter((error) => error.text))
const logEntries = computed(() => (Array.isArray(props.p4Logs?.entries) ? props.p4Logs.entries : []))
const logState = computed(() => {
  if (props.p4Logs?.sinkEnabled === false) return t('diagnostics.console.sinkDisabled')
  if (props.p4Logs?.sinkInstalled === false) return t('diagnostics.console.sinkMissing')
  return props.p4LogsStreaming ? t('diagnostics.console.streaming') : t('diagnostics.console.reconnecting')
})
const p4LogsSubtitle = computed(() => t('diagnostics.console.summary', {
  state: logState.value,
  count: props.p4Logs?.count ?? 0,
  sequence: props.p4Logs?.lastSequence ?? 0,
}))
const logText = computed(() => {
  if (logEntries.value.length === 0) return t('diagnostics.console.empty')
  return logEntries.value
    .map((entry) => `${formatUptime(entry.uptimeMs)} #${entry.sequence} ${entry.line}`)
    .join('\n')
})

function formatUptime(ms) {
  const totalSeconds = Math.floor((Number(ms) || 0) / 1000)
  const hours = Math.floor(totalSeconds / 3600)
  const minutes = Math.floor((totalSeconds % 3600) / 60)
  const seconds = totalSeconds % 60
  if (hours > 0) return `${hours}h ${String(minutes).padStart(2, '0')}m ${String(seconds).padStart(2, '0')}s`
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
    mqtt: props.mqtt,
    usbDevices: props.usbDevices,
    p4Logs: props.p4Logs,
    errors: {
      h2Status: props.h2StatusError || null,
      networkStatus: props.networkStatusError || null,
      mqtt: props.mqttError || null,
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
</script>

<template>
  <div class="d-flex flex-column ga-6">
    <PageHeader :title="t('diagnostics.title')" :subtitle="t('diagnostics.subtitle')">
      <template #actions>
        <v-btn variant="outlined" size="small" :disabled="loading" :loading="loading" @click="$emit('refresh')">
          <template #prepend><RefreshCw :size="16" :class="{ 'is-spinning': loading }" /></template>
          {{ t('diagnostics.actions.refresh') }}
        </v-btn>
        <v-btn variant="outlined" size="small" @click="downloadSnapshot">
          <template #prepend><Download :size="16" /></template>
          {{ t('diagnostics.actions.snapshot') }}
        </v-btn>
      </template>
    </PageHeader>

    <v-alert
      v-for="error in errors"
      :key="error.id"
      :title="error.title"
      :text="error.text"
      type="error"
      variant="tonal"
      role="alert"
    />

    <v-card>
      <v-tabs v-model="activeTab" color="primary" grow>
        <v-tab value="console">
          <Terminal :size="18" class="mr-2" />
          {{ t('diagnostics.tabs.console') }}
        </v-tab>
        <v-tab value="raw">{{ t('diagnostics.tabs.raw') }}</v-tab>
      </v-tabs>
      <v-divider />

      <v-window v-model="activeTab">
        <v-window-item value="console">
          <div class="pa-4 pa-sm-6">
            <v-toolbar color="transparent" density="compact">
              <v-toolbar-title>
                <div class="text-subtitle-1 font-weight-medium">{{ t('diagnostics.console.title') }}</div>
                <div class="text-caption text-medium-emphasis">{{ p4LogsSubtitle }}</div>
              </v-toolbar-title>
              <template #append>
                <v-btn
                  icon
                  variant="text"
                  :aria-label="t('diagnostics.actions.maximize')"
                  :title="t('diagnostics.actions.maximize')"
                  @click="consoleDialogOpen = true"
                >
                  <Maximize2 :size="18" />
                </v-btn>
                <v-btn
                  icon
                  variant="text"
                  :disabled="p4LogsLoading"
                  :loading="p4LogsLoading"
                  :aria-label="t('diagnostics.actions.refreshLogs')"
                  :title="t('diagnostics.actions.refreshLogs')"
                  @click="$emit('refreshLogs')"
                >
                  <RefreshCw :size="18" :class="{ 'is-spinning': p4LogsLoading }" />
                </v-btn>
              </template>
            </v-toolbar>
            <pre class="web-console-output mt-4" tabindex="0">{{ logText }}</pre>
          </div>
        </v-window-item>

        <v-window-item value="raw">
          <div class="pa-4 pa-sm-6">
            <p class="text-body-2 text-medium-emphasis mb-4">{{ t('diagnostics.raw.description') }}</p>
            <v-expansion-panels v-model="rawPanels" multiple>
              <v-expansion-panel v-for="payload in payloads" :key="payload.id" :value="payload.id">
                <v-expansion-panel-title>{{ payload.title }}</v-expansion-panel-title>
                <v-expansion-panel-text>
                  <JsonBlock :value="payload.value" :empty-text="t('diagnostics.raw.empty')" />
                </v-expansion-panel-text>
              </v-expansion-panel>
            </v-expansion-panels>
          </div>
        </v-window-item>
      </v-window>
    </v-card>

    <v-dialog v-model="consoleDialogOpen" fullscreen transition="dialog-bottom-transition" aria-labelledby="diagnostics-console-dialog-title">
      <v-card class="d-flex flex-column">
        <v-toolbar color="primary">
          <v-btn icon :aria-label="t('diagnostics.actions.closeConsole')" :title="t('diagnostics.actions.closeConsole')" @click="consoleDialogOpen = false">
            <X :size="20" />
          </v-btn>
          <v-toolbar-title id="diagnostics-console-dialog-title">{{ t('diagnostics.console.title') }}</v-toolbar-title>
          <template #append>
            <v-btn icon :disabled="p4LogsLoading" :loading="p4LogsLoading" :aria-label="t('diagnostics.actions.refreshLogs')" @click="$emit('refreshLogs')">
              <RefreshCw :size="18" :class="{ 'is-spinning': p4LogsLoading }" />
            </v-btn>
          </template>
        </v-toolbar>
        <v-card-text class="diagnostics-console-dialog__content flex-grow-1 pa-4">
          <pre class="web-console-output web-console-output--fullscreen" tabindex="0">{{ logText }}</pre>
        </v-card-text>
      </v-card>
    </v-dialog>
  </div>
</template>

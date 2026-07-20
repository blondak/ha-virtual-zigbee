<script setup>
import { computed, onBeforeUnmount, ref, watch } from 'vue'
import { Upload } from '@lucide/vue'
import JsonBlock from '../components/ui/JsonBlock.vue'
import PageHeader from '../components/ui/PageHeader.vue'
import { toneColor } from '../utils/vuetifyTone'

const props = defineProps({
  ota: {
    type: Object,
    default: null,
  },
  firmwareFile: {
    type: Object,
    default: null,
  },
  uploadError: {
    type: String,
    default: '',
  },
  uploadMessage: {
    type: String,
    default: '',
  },
  uploadProgress: {
    type: Number,
    default: 0,
  },
  uploading: {
    type: Boolean,
    default: false,
  },
  h2Link: {
    type: Object,
    default: null,
  },
  h2Status: {
    type: Object,
    default: null,
  },
  h2FirmwareFile: {
    type: Object,
    default: null,
  },
  h2UploadError: {
    type: String,
    default: '',
  },
  h2UploadMessage: {
    type: String,
    default: '',
  },
  h2UploadProgress: {
    type: Number,
    default: 0,
  },
  h2UploadStats: {
    type: Object,
    default: () => ({}),
  },
  h2Uploading: {
    type: Boolean,
    default: false,
  },
  uiMode: {
    type: String,
    default: 'standard',
  },
})

defineEmits(['fileChange', 'upload', 'h2FileChange', 'h2Upload'])

const nowMs = ref(Date.now())
let uploadClockTimer = 0

const p4App = computed(() => props.ota?.app ?? {})
const p4Build = computed(() => props.ota?.build ?? {})
const p4Version = computed(() => p4App.value.version ?? '-')
const p4State = computed(() => props.ota?.state ?? 'unknown')
const p4StateTone = computed(() => (['valid', 'new', 'pending_verify', 'factory'].includes(p4State.value) ? 'success' : 'warning'))
const h2Reachable = computed(() => Boolean(props.h2Status?.reachable))
const h2Firmware = computed(() => props.h2Status?.firmware ?? {})
const h2Version = computed(() => h2Firmware.value.version ?? '-')
const h2FlashSupported = computed(() => Boolean(props.h2Link?.firmwareFlashSupported))
const h2FlashTone = computed(() => (h2FlashSupported.value ? 'success' : 'warning'))
const h2RuntimeTone = computed(() => (h2Reachable.value ? 'success' : 'warning'))
const debugMode = computed(() => props.uiMode === 'debug')
const h2TransportRestartPending = computed(() => Boolean(props.h2Link?.requiresRestart))
const reportedH2UartBaud = computed(() => {
  const baud = props.h2Status?.uart?.activeBaud ?? props.h2Link?.uart?.activeBaud ?? props.h2Link?.uart?.baud
  return Number.isFinite(baud) && baud > 0 ? baud : 0
})
const h2FlashBaud = computed(() => reportedH2UartBaud.value || 460800)
const h2FlashBaudLabel = computed(() => (reportedH2UartBaud.value > 0 ? `${reportedH2UartBaud.value} baud` : `${h2FlashBaud.value} baud default`))
const h2FirmwareSize = computed(() => Math.max(0, Number(props.h2FirmwareFile?.size ?? 0)))
const h2UploadTotalBytes = computed(() => {
  const totalBytes = Number(props.h2UploadStats?.totalBytes ?? 0)
  return Math.max(totalBytes, h2FirmwareSize.value)
})
const h2UploadLoadedBytes = computed(() => {
  const loadedBytes = Number(props.h2UploadStats?.loadedBytes ?? 0)
  if (loadedBytes > 0) {
    return Math.min(loadedBytes, h2UploadTotalBytes.value)
  }

  if (props.h2UploadProgress > 0 && h2UploadTotalBytes.value > 0) {
    return Math.round((h2UploadTotalBytes.value * props.h2UploadProgress) / 100)
  }

  return 0
})
const h2UploadStartedAt = computed(() => Number(props.h2UploadStats?.startedAt ?? 0))
const h2UploadFinishedAt = computed(() => Number(props.h2UploadStats?.finishedAt ?? 0))
const h2UploadElapsedMs = computed(() => {
  if (h2UploadStartedAt.value <= 0) {
    return 0
  }

  const endAt = props.h2Uploading ? nowMs.value : h2UploadFinishedAt.value || Number(props.h2UploadStats?.updatedAt ?? 0) || nowMs.value
  return Math.max(0, endAt - h2UploadStartedAt.value)
})
const estimatedH2FlashBytesPerSecond = computed(() => Math.max(1024, (h2FlashBaud.value / 10) * 0.45))
const plannedH2FlashMs = computed(() => {
  if (h2UploadTotalBytes.value <= 0) {
    return 0
  }

  return (h2UploadTotalBytes.value / estimatedH2FlashBytesPerSecond.value) * 1000 + 3500
})
const h2UploadRateBytesPerSecond = computed(() => {
  const elapsedSeconds = h2UploadElapsedMs.value / 1000
  if (h2UploadLoadedBytes.value <= 0 || elapsedSeconds < 0.5) {
    return 0
  }

  return h2UploadLoadedBytes.value / elapsedSeconds
})
const h2UploadRemainingMs = computed(() => {
  const remainingBytes = Math.max(0, h2UploadTotalBytes.value - h2UploadLoadedBytes.value)
  if (remainingBytes <= 0 || h2UploadRateBytesPerSecond.value <= 0) {
    return 0
  }

  return (remainingBytes / h2UploadRateBytesPerSecond.value) * 1000
})
const h2EstimatedFlashLabel = computed(() => (plannedH2FlashMs.value > 0 ? `~${formatDuration(plannedH2FlashMs.value, true)}` : '-'))
const h2UploadRemainingLabel = computed(() => {
  if (props.h2Uploading && props.h2UploadProgress >= 100) {
    return 'finalizing'
  }

  if (props.h2Uploading && h2UploadRemainingMs.value > 0) {
    return `~${formatDuration(h2UploadRemainingMs.value, true)}`
  }

  if (props.h2Uploading && plannedH2FlashMs.value > 0) {
    return h2EstimatedFlashLabel.value
  }

  if (props.h2UploadProgress >= 100 && h2UploadFinishedAt.value > 0) {
    return 'done'
  }

  return h2EstimatedFlashLabel.value
})
const h2UploadElapsedLabel = computed(() => (h2UploadElapsedMs.value > 0 ? formatDuration(h2UploadElapsedMs.value) : '-'))
const h2UploadRateLabel = computed(() => formatBytesPerSecond(h2UploadRateBytesPerSecond.value))
const h2UploadTimingItems = computed(() => {
  if (!props.h2FirmwareFile) {
    return []
  }

  if (props.h2Uploading || props.h2UploadProgress > 0) {
    return [
      { label: 'Remaining', value: h2UploadRemainingLabel.value },
      { label: 'Elapsed', value: h2UploadElapsedLabel.value },
      { label: 'Rate', value: h2UploadRateLabel.value },
    ]
  }

  return [
    { label: 'Estimated time', value: h2EstimatedFlashLabel.value },
    { label: 'UART', value: h2FlashBaudLabel.value },
  ]
})
const h2FlashBlocker = computed(() => {
  if (!h2FlashSupported.value) {
    if (h2TransportRestartPending.value) {
      return 'Restart P4 to apply the selected H2 transport before flashing.'
    }
    return 'Select a transport that supports H2 firmware flashing in Connections.'
  }
  if (!props.h2FirmwareFile) {
    return 'Select an ESP32-H2 application image before flashing.'
  }
  if (props.h2Uploading) {
    return 'H2 firmware upload is already running.'
  }
  if (!h2Reachable.value) {
    return 'H2 runtime is offline; flashing can still work if BOOT/RESET wiring is available.'
  }
  return ''
})
const canUploadH2Firmware = computed(() => Boolean(props.h2FirmwareFile) && h2FlashSupported.value && !props.h2Uploading)
const h2FlashReadinessItems = computed(() => [
  {
    label: 'Transport',
    value: props.h2Link?.transport || '-',
    tone: h2FlashSupported.value ? 'success' : 'warning',
  },
  {
    label: 'H2 runtime',
    value: h2Reachable.value ? 'online' : 'offline',
    tone: h2Reachable.value ? 'success' : 'warning',
  },
  {
    label: 'Image',
    value: props.h2FirmwareFile ? formatBytes(props.h2FirmwareFile.size) : 'not selected',
    tone: props.h2FirmwareFile ? 'success' : 'neutral',
  },
])

watch(
  () => props.h2Uploading,
  (uploading) => {
    nowMs.value = Date.now()
    if (uploading && uploadClockTimer === 0) {
      uploadClockTimer = window.setInterval(() => {
        nowMs.value = Date.now()
      }, 1000)
      return
    }

    if (!uploading && uploadClockTimer !== 0) {
      window.clearInterval(uploadClockTimer)
      uploadClockTimer = 0
    }
  },
  { immediate: true },
)

onBeforeUnmount(() => {
  if (uploadClockTimer !== 0) {
    window.clearInterval(uploadClockTimer)
    uploadClockTimer = 0
  }
})

function formatDuration(value, roundUp = false) {
  if (!Number.isFinite(value) || value <= 0) {
    return '-'
  }

  const totalSeconds = roundUp ? Math.ceil(value / 1000) : Math.floor(value / 1000)
  const minutes = Math.floor(totalSeconds / 60)
  const seconds = totalSeconds % 60

  if (minutes > 0) {
    return `${minutes}m ${seconds}s`
  }
  return `${seconds}s`
}

function formatBytes(value) {
  if (!Number.isFinite(value) || value <= 0) {
    return '-'
  }

  if (value >= 1024 * 1024) {
    return `${(value / (1024 * 1024)).toFixed(1)} MiB`
  }

  if (value >= 1024) {
    return `${(value / 1024).toFixed(1)} KiB`
  }

  return `${Math.round(value)} B`
}

function formatBytesPerSecond(value) {
  if (!Number.isFinite(value) || value <= 0) {
    return '-'
  }

  if (value >= 1024 * 1024) {
    return `${(value / (1024 * 1024)).toFixed(1)} MiB/s`
  }

  if (value >= 1024) {
    return `${(value / 1024).toFixed(1)} KiB/s`
  }

  return `${Math.round(value)} B/s`
}
</script>

<template>
  <div class="page-stack">
    <PageHeader title="Firmware" subtitle="P4 and H2 firmware status and upload" />

    <v-row dense tag="section" aria-label="Firmware summary">
      <v-col cols="12" sm="6" lg="3">
        <v-card tag="article" class="summary-tile" variant="flat">
          <span>P4 firmware</span>
          <strong>{{ p4Version }}</strong>
          <small>{{ p4Build.compact || p4Build.timestamp || '-' }}</small>
          <v-chip size="small" :color="toneColor(p4StateTone)">{{ p4State }}</v-chip>
        </v-card>
      </v-col>
      <v-col cols="12" sm="6" lg="3">
        <v-card tag="article" class="summary-tile" variant="flat">
          <span>H2 firmware</span>
          <strong>{{ h2Version }}</strong>
          <small>{{ h2Firmware.buildTimestamp || h2Status?.message || '-' }}</small>
          <v-chip size="small" :color="toneColor(h2RuntimeTone)">{{ h2Reachable ? 'online' : 'offline' }}</v-chip>
        </v-card>
      </v-col>
      <v-col cols="12" sm="6" lg="3">
        <v-card tag="article" class="summary-tile" variant="flat">
          <span>H2 flasher</span>
          <strong>{{ h2FlashSupported ? 'Ready' : 'Pending' }}</strong>
          <small>{{ h2Link?.transport || '-' }}</small>
          <v-chip size="small" :color="toneColor(h2FlashTone)">{{ h2FlashSupported ? 'ready' : 'pending' }}</v-chip>
        </v-card>
      </v-col>
      <v-col cols="12" sm="6" lg="3">
        <v-card tag="article" class="summary-tile" variant="flat">
          <span>Next partition</span>
          <strong>{{ ota?.next?.label || '-' }}</strong>
          <small>{{ ota?.next ? formatBytes(ota.next.size) : '-' }}</small>
          <v-chip size="small" color="secondary">ota</v-chip>
        </v-card>
      </v-col>
    </v-row>

    <v-row dense align="start">
      <v-col cols="12" md="6">
      <v-card class="panel-card" variant="flat">
        <v-card-item>
          <v-card-title>P4 Status</v-card-title>
        </v-card-item>
        <v-card-text>
        <div class="detail-grid">
          <div>
            <span>Project</span>
            <strong>{{ p4App.project || '-' }}</strong>
          </div>
          <div>
            <span>IDF</span>
            <strong>{{ p4App.idf || '-' }}</strong>
          </div>
          <div>
            <span>Running</span>
            <strong>{{ ota?.running?.label || '-' }}</strong>
          </div>
          <div>
            <span>Boot</span>
            <strong>{{ ota?.boot?.label || '-' }}</strong>
          </div>
          <div>
            <span>Next</span>
            <strong>{{ ota?.next?.label || '-' }}</strong>
          </div>
          <div>
            <span>State</span>
            <strong>{{ p4State }}</strong>
          </div>
        </div>
        </v-card-text>
      </v-card>
      </v-col>

      <v-col cols="12" md="6">
      <v-card class="panel-card" variant="flat">
        <v-card-item>
          <v-card-title>P4 Firmware Upload</v-card-title>
          <v-card-subtitle>ESP32-P4 application image</v-card-subtitle>
        </v-card-item>
        <v-card-text>
        <form class="firmware-form" @submit.prevent="$emit('upload')">
          <v-file-input label="App image" accept=".bin,application/octet-stream" :disabled="uploading" hide-details @update:model-value="$emit('fileChange', $event)" />

          <div class="selected-file" aria-live="polite">
            <strong>{{ firmwareFile ? firmwareFile.name : 'No file selected' }}</strong>
            <span v-if="firmwareFile">{{ formatBytes(firmwareFile.size) }}</span>
          </div>

          <div v-if="uploading || uploadProgress > 0" class="progress-row">
            <v-progress-linear color="primary" rounded height="12" :model-value="uploadProgress" />
            <span>{{ uploadProgress }}%</span>
          </div>

          <v-btn color="primary" variant="flat" type="submit" :disabled="!firmwareFile || uploading" :loading="uploading" block>
            <template #prepend>
              <Upload :size="17" />
            </template>
            {{ uploading ? 'Uploading' : 'Upload to P4' }}
          </v-btn>

          <v-alert v-if="uploadMessage" :text="uploadMessage" type="success" role="status" />
          <v-alert v-if="uploadError" title="P4 upload failed" :text="uploadError" type="error" role="alert" />
        </form>
        </v-card-text>
      </v-card>
      </v-col>

      <v-col cols="12" md="6">
      <v-card class="panel-card" variant="flat">
        <v-card-item>
          <v-card-title>H2 Status</v-card-title>
        </v-card-item>
        <v-card-text>
        <div class="detail-grid">
          <div>
            <span>Firmware</span>
            <strong>{{ h2Firmware.name || '-' }}</strong>
          </div>
          <div>
            <span>Version</span>
            <strong>{{ h2Version }}</strong>
          </div>
          <div>
            <span>IDF</span>
            <strong>{{ h2Firmware.idf || '-' }}</strong>
          </div>
          <div>
            <span>Build</span>
            <strong>{{ h2Firmware.buildTimestamp || '-' }}</strong>
          </div>
          <div>
            <span>Transport</span>
            <strong>{{ h2Link?.transport || '-' }}</strong>
          </div>
          <div>
            <span>UART</span>
            <strong>{{ h2FlashBaudLabel }}</strong>
          </div>
        </div>
        </v-card-text>
      </v-card>
      </v-col>

      <v-col cols="12" md="6">
      <v-card class="panel-card" variant="flat">
        <v-card-item>
          <v-card-title>H2 Firmware Upload</v-card-title>
          <v-card-subtitle>ESP32-H2 application image</v-card-subtitle>
        </v-card-item>
        <v-card-text>
        <form class="firmware-form" @submit.prevent="$emit('h2Upload')">
          <div class="mode-status-row">
            <v-chip size="small" :color="toneColor(h2FlashTone)">{{ h2FlashSupported ? 'flasher ready' : 'flasher pending' }}</v-chip>
            <v-chip size="small" :color="toneColor(h2RuntimeTone)">{{ h2Reachable ? 'H2 online' : 'H2 offline' }}</v-chip>
          </div>

          <div class="action-panel action-panel--compact">
            <div>
              <span class="section-label">Flash readiness</span>
              <strong>{{ h2FlashSupported ? 'H2 flasher configured' : 'H2 flasher not ready' }}</strong>
              <p>{{ h2FlashBlocker || 'Ready to upload the selected H2 application image.' }}</p>
            </div>
          </div>

          <v-row dense aria-label="H2 flash readiness">
            <v-col v-for="item in h2FlashReadinessItems" :key="item.label" cols="12" sm="4">
            <div class="readiness-item">
              <span>{{ item.label }}</span>
              <strong>{{ item.value }}</strong>
              <v-chip size="small" :color="toneColor(item.tone)">{{ item.tone === 'success' ? 'ready' : item.tone }}</v-chip>
            </div>
            </v-col>
          </v-row>

          <v-file-input label="H2 app image" accept=".bin,application/octet-stream" :disabled="h2Uploading" hide-details @update:model-value="$emit('h2FileChange', $event)" />

          <div class="selected-file" aria-live="polite">
            <strong>{{ h2FirmwareFile ? h2FirmwareFile.name : 'No file selected' }}</strong>
            <span v-if="h2FirmwareFile">{{ formatBytes(h2FirmwareFile.size) }}</span>
          </div>

          <div v-if="h2Uploading || h2UploadProgress > 0" class="progress-row">
            <v-progress-linear color="primary" rounded height="12" :model-value="h2UploadProgress" />
            <span>{{ h2UploadProgress }}%</span>
          </div>

          <div v-if="h2UploadTimingItems.length > 0" class="upload-timing-grid" aria-live="polite">
            <div v-for="item in h2UploadTimingItems" :key="item.label">
              <span>{{ item.label }}</span>
              <strong>{{ item.value }}</strong>
            </div>
          </div>

          <v-btn
            color="primary"
            variant="flat"
            type="submit"
            :disabled="!canUploadH2Firmware"
            :loading="h2Uploading"
            :title="h2FlashBlocker || undefined"
            block
          >
            <template #prepend>
              <Upload :size="17" />
            </template>
            {{ h2Uploading ? 'Uploading' : 'Flash H2' }}
          </v-btn>

          <v-alert v-if="h2UploadMessage" :text="h2UploadMessage" type="success" role="status" />
          <v-alert v-if="h2UploadError" title="H2 flash failed" :text="h2UploadError" type="error" role="alert" />
        </form>
        </v-card-text>
      </v-card>
      </v-col>
    </v-row>

    <v-card v-if="debugMode" class="panel-card" variant="flat">
      <v-card-item>
        <v-card-title>Raw OTA Status</v-card-title>
      </v-card-item>
      <v-card-text>
        <JsonBlock :value="ota" empty-text="No OTA status" />
      </v-card-text>
    </v-card>
  </div>
</template>

<script setup>
import { computed, onBeforeUnmount, ref, watch } from 'vue'
import { useI18n } from 'vue-i18n'
import { ArchiveRestore, CloudDownload, Cpu, Download, Radio, RefreshCw, RotateCcw, Upload } from '@lucide/vue'
import JsonBlock from '../components/ui/JsonBlock.vue'
import PageHeader from '../components/ui/PageHeader.vue'
import { toneColor } from '../utils/vuetifyTone'

const props = defineProps({
  ota: {
    type: Object,
    default: null,
  },
  onlineUpdate: {
    type: Object,
    default: null,
  },
  onlineUpdateLoading: {
    type: Boolean,
    default: false,
  },
  onlineUpdateSaving: {
    type: Boolean,
    default: false,
  },
  onlineUpdateError: {
    type: String,
    default: '',
  },
  firmwareFile: {
    type: Object,
    default: null,
  },
  uploadError: {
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
  backupLoading: {
    type: Boolean,
    default: false,
  },
  backupError: {
    type: String,
    default: '',
  },
  restoring: {
    type: Boolean,
    default: false,
  },
  restoreError: {
    type: String,
    default: '',
  },
  uiMode: {
    type: String,
    default: 'standard',
  },
})

const emit = defineEmits({
  fileChange: null,
  upload: null,
  h2FileChange: null,
  h2Upload: null,
  backup: null,
  restore: (file) => typeof File === 'undefined' || file instanceof File,
  onlineSettings: (settings) => Boolean(settings?.channel) && typeof settings?.automaticChecks === 'boolean',
  onlineCheck: null,
  onlineInstall: (options) => typeof options?.force === 'boolean',
})

const { t } = useI18n({ useScope: 'global' })
const activeTab = ref('online')
const updateChannel = ref('stable')
const automaticChecks = ref(true)
const onlineInstallDialogOpen = ref(false)
const onlineInstallForced = ref(false)
const uploadDialogOpen = ref(false)
const uploadTarget = ref('')
const restoreFile = ref(null)
const restoreDialogOpen = ref(false)
const nowMs = ref(Date.now())
let uploadClockTimer = 0

const p4App = computed(() => props.ota?.app ?? {})
const p4Build = computed(() => props.ota?.build ?? {})
const p4Version = computed(() => p4App.value.version ?? '-')
const p4State = computed(() => props.ota?.state ?? 'unknown')
const p4StatePresentation = computed(() => {
  if (p4State.value === 'valid') {
    return { label: t('firmware.p4.states.verified'), tone: 'success', detail: '' }
  }
  if (p4State.value === 'factory') {
    return { label: t('firmware.p4.states.factory'), tone: 'success', detail: '' }
  }
  if (p4State.value === 'new' || p4State.value === 'pending_verify') {
    return { label: t('firmware.p4.states.verificationPending'), tone: 'warning', detail: '' }
  }
  if (p4State.value === 'invalid') {
    return { label: t('firmware.p4.states.invalid'), tone: 'error', detail: '' }
  }
  if (p4State.value === 'aborted') {
    return { label: t('firmware.p4.states.aborted'), tone: 'error', detail: '' }
  }
  return {
    label: t('firmware.p4.states.running'),
    tone: 'success',
    detail: t('firmware.p4.states.notRecorded'),
  }
})
const p4Summary = computed(() => {
  const build = p4Build.value.compact || p4Build.value.timestamp || t('firmware.values.buildUnavailable')
  return p4StatePresentation.value.detail ? `${build} · ${p4StatePresentation.value.detail}` : build
})
const h2Reachable = computed(() => Boolean(props.h2Status?.reachable))
const h2Firmware = computed(() => props.h2Status?.firmware ?? {})
const h2Version = computed(() => h2Firmware.value.version ?? '-')
const availableUpdate = computed(() => props.onlineUpdate?.available ?? null)
const onlineUpdateAvailable = computed(() => Boolean(
  availableUpdate.value?.p4?.updateAvailable || availableUpdate.value?.h2?.updateAvailable,
))
const onlineUpdateBusy = computed(() => Boolean(props.onlineUpdate?.busy))
const onlineInstallSupported = computed(() => props.onlineUpdate?.installSupported !== false)
const onlineCurrentP4 = computed(() => props.onlineUpdate?.current?.p4 || p4Version.value)
const onlineCurrentH2 = computed(() => props.onlineUpdate?.current?.h2 || h2Version.value)
const channelItems = computed(() => [
  { title: t('firmware.online.channels.stable'), value: 'stable' },
  { title: t('firmware.online.channels.beta'), value: 'beta' },
])
const h2FlashSupported = computed(() => Boolean(props.h2Link?.firmwareFlashSupported))
const h2TransportRestartPending = computed(() => Boolean(props.h2Link?.requiresRestart))
const advancedMode = computed(() => props.uiMode !== 'standard')
const debugMode = computed(() => props.uiMode === 'debug')
const selectedUploadFile = computed(() => (uploadTarget.value === 'h2' ? props.h2FirmwareFile : props.firmwareFile))
const uploadDialogTitle = computed(() => t(`firmware.uploadDialog.${uploadTarget.value || 'p4'}.title`))
const uploadDialogTargetLabel = computed(() => t(`firmware.uploadDialog.${uploadTarget.value || 'p4'}.target`))
const uploadDialogImpact = computed(() => t(`firmware.uploadDialog.${uploadTarget.value || 'p4'}.impact`))

const reportedH2UartBaud = computed(() => {
  const baud = props.h2Status?.uart?.activeBaud ?? props.h2Link?.uart?.activeBaud ?? props.h2Link?.uart?.baud
  return Number.isFinite(baud) && baud > 0 ? baud : 0
})
const h2FlashBaud = computed(() => reportedH2UartBaud.value || 460800)
const h2FlashBaudLabel = computed(() => (
  reportedH2UartBaud.value > 0
    ? t('firmware.values.baud', { value: reportedH2UartBaud.value })
    : t('firmware.values.defaultBaud', { value: h2FlashBaud.value })
))
const h2FirmwareSize = computed(() => Math.max(0, Number(props.h2FirmwareFile?.size ?? 0)))
const h2UploadTotalBytes = computed(() => Math.max(Number(props.h2UploadStats?.totalBytes ?? 0), h2FirmwareSize.value))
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
  const endAt = props.h2Uploading
    ? nowMs.value
    : h2UploadFinishedAt.value || Number(props.h2UploadStats?.updatedAt ?? 0) || nowMs.value
  return Math.max(0, endAt - h2UploadStartedAt.value)
})
const estimatedH2FlashBytesPerSecond = computed(() => Math.max(1024, (h2FlashBaud.value / 10) * 0.45))
const plannedH2FlashMs = computed(() => (
  h2UploadTotalBytes.value > 0
    ? (h2UploadTotalBytes.value / estimatedH2FlashBytesPerSecond.value) * 1000 + 3500
    : 0
))
const h2UploadRateBytesPerSecond = computed(() => {
  const elapsedSeconds = h2UploadElapsedMs.value / 1000
  return h2UploadLoadedBytes.value > 0 && elapsedSeconds >= 0.5
    ? h2UploadLoadedBytes.value / elapsedSeconds
    : 0
})
const h2UploadRemainingMs = computed(() => {
  const remainingBytes = Math.max(0, h2UploadTotalBytes.value - h2UploadLoadedBytes.value)
  return remainingBytes > 0 && h2UploadRateBytesPerSecond.value > 0
    ? (remainingBytes / h2UploadRateBytesPerSecond.value) * 1000
    : 0
})
const h2EstimatedFlashLabel = computed(() => (plannedH2FlashMs.value > 0 ? `~${formatDuration(plannedH2FlashMs.value, true)}` : '-'))
const h2UploadRemainingLabel = computed(() => {
  if (props.h2Uploading && props.h2UploadProgress >= 100) return t('firmware.values.finalizing')
  if (props.h2Uploading && h2UploadRemainingMs.value > 0) return `~${formatDuration(h2UploadRemainingMs.value, true)}`
  if (props.h2Uploading && plannedH2FlashMs.value > 0) return h2EstimatedFlashLabel.value
  if (props.h2UploadProgress >= 100 && h2UploadFinishedAt.value > 0) return t('firmware.values.done')
  return h2EstimatedFlashLabel.value
})
const h2UploadTimingItems = computed(() => {
  if (!props.h2FirmwareFile) return []
  if (props.h2Uploading || props.h2UploadProgress > 0) {
    return [
      { label: t('firmware.fields.remaining'), value: h2UploadRemainingLabel.value },
      { label: t('firmware.fields.elapsed'), value: h2UploadElapsedMs.value > 0 ? formatDuration(h2UploadElapsedMs.value) : '-' },
      { label: t('firmware.fields.rate'), value: formatBytesPerSecond(h2UploadRateBytesPerSecond.value) },
    ]
  }
  return [
    { label: t('firmware.fields.estimatedTime'), value: h2EstimatedFlashLabel.value },
    { label: t('firmware.fields.uart'), value: h2FlashBaudLabel.value },
  ]
})
const h2Readiness = computed(() => {
  if (!h2FlashSupported.value && h2TransportRestartPending.value) {
    return { type: 'warning', text: t('firmware.h2.restartRequired') }
  }
  if (!h2FlashSupported.value) {
    return { type: 'warning', text: t('firmware.h2.transportRequired') }
  }
  if (!h2Reachable.value) {
    return { type: 'warning', text: t('firmware.h2.offline') }
  }
  return { type: 'success', text: t('firmware.h2.ready') }
})
const h2FlashBlocker = computed(() => {
  if (!h2FlashSupported.value) return h2Readiness.value.text
  if (!props.h2FirmwareFile) return t('firmware.h2.selectImage')
  if (props.h2Uploading) return t('firmware.h2.uploadRunning')
  return ''
})
const canUploadH2Firmware = computed(() => Boolean(props.h2FirmwareFile) && h2FlashSupported.value && !props.h2Uploading)
const p4TechnicalItems = computed(() => [
  { label: t('firmware.fields.project'), value: p4App.value.project || '-' },
  { label: t('firmware.fields.idf'), value: p4App.value.idf || '-' },
  { label: t('firmware.fields.running'), value: props.ota?.running?.label || '-' },
  { label: t('firmware.fields.boot'), value: props.ota?.boot?.label || '-' },
  { label: t('firmware.fields.next'), value: props.ota?.next?.label || '-' },
  { label: t('firmware.fields.state'), value: p4State.value },
])
const h2TechnicalItems = computed(() => [
  { label: t('firmware.fields.firmware'), value: h2Firmware.value.name || '-' },
  { label: t('firmware.fields.version'), value: h2Version.value },
  { label: t('firmware.fields.idf'), value: h2Firmware.value.idf || '-' },
  { label: t('firmware.fields.build'), value: h2Firmware.value.buildTimestamp || '-' },
  { label: t('firmware.fields.transport'), value: props.h2Link?.transport || '-' },
  { label: t('firmware.fields.uart'), value: h2FlashBaudLabel.value },
])

watch(
  () => props.h2Uploading,
  (uploading) => {
    nowMs.value = Date.now()
    if (uploading && uploadClockTimer === 0) {
      uploadClockTimer = window.setInterval(() => {
        nowMs.value = Date.now()
      }, 1000)
    } else if (!uploading && uploadClockTimer !== 0) {
      window.clearInterval(uploadClockTimer)
      uploadClockTimer = 0
    }
  },
  { immediate: true },
)

watch(
  () => [props.onlineUpdate?.channel, props.onlineUpdate?.automaticChecks],
  ([channel, automatic]) => {
    if (channel === 'stable' || channel === 'beta') updateChannel.value = channel
    if (typeof automatic === 'boolean') automaticChecks.value = automatic
  },
  { immediate: true },
)

onBeforeUnmount(() => {
  if (uploadClockTimer !== 0) window.clearInterval(uploadClockTimer)
})

function openUploadConfirmation(target) {
  const file = target === 'h2' ? props.h2FirmwareFile : props.firmwareFile
  if (!file) return
  uploadTarget.value = target
  uploadDialogOpen.value = true
}

function confirmUpload() {
  const target = uploadTarget.value
  uploadDialogOpen.value = false
  uploadTarget.value = ''
  if (target === 'h2') emit('h2Upload')
  if (target === 'p4') emit('upload')
}

function updateRestoreFile(payload) {
  restoreFile.value = Array.isArray(payload) ? payload[0] ?? null : payload
}

function confirmRestore() {
  if (!restoreFile.value) return
  restoreDialogOpen.value = false
  emit('restore', restoreFile.value)
}

function saveOnlineSettings() {
  emit('onlineSettings', {
    channel: updateChannel.value,
    automaticChecks: automaticChecks.value,
  })
}

function openOnlineInstallConfirmation(force = false) {
  onlineInstallForced.value = force
  onlineInstallDialogOpen.value = true
}

function closeOnlineInstallConfirmation() {
  onlineInstallDialogOpen.value = false
  onlineInstallForced.value = false
}

function confirmOnlineInstall() {
  const force = onlineInstallForced.value
  closeOnlineInstallConfirmation()
  emit('onlineInstall', { force })
}

function formatDuration(value, roundUp = false) {
  if (!Number.isFinite(value) || value <= 0) return '-'
  const totalSeconds = roundUp ? Math.ceil(value / 1000) : Math.floor(value / 1000)
  const minutes = Math.floor(totalSeconds / 60)
  const seconds = totalSeconds % 60
  return minutes > 0 ? `${minutes}m ${seconds}s` : `${seconds}s`
}

function formatBytes(value) {
  if (!Number.isFinite(value) || value <= 0) return '-'
  if (value >= 1024 * 1024) return `${(value / (1024 * 1024)).toFixed(1)} MiB`
  if (value >= 1024) return `${(value / 1024).toFixed(1)} KiB`
  return `${Math.round(value)} B`
}

function formatBytesPerSecond(value) {
  if (!Number.isFinite(value) || value <= 0) return '-'
  if (value >= 1024 * 1024) return `${(value / (1024 * 1024)).toFixed(1)} MiB/s`
  if (value >= 1024) return `${(value / 1024).toFixed(1)} KiB/s`
  return `${Math.round(value)} B/s`
}
</script>

<template>
  <div class="d-flex flex-column ga-6">
    <PageHeader :title="t('firmware.title')" :subtitle="t('firmware.subtitle')" />

    <v-card>
      <v-tabs v-model="activeTab" color="primary" grow show-arrows>
        <v-tab value="online">
          <CloudDownload :size="18" class="mr-2" />
          {{ t('firmware.tabs.online') }}
        </v-tab>
        <v-tab value="p4">
          <Cpu :size="18" class="mr-2" />
          {{ t('firmware.tabs.p4') }}
        </v-tab>
        <v-tab value="h2">
          <Radio :size="18" class="mr-2" />
          {{ t('firmware.tabs.h2') }}
        </v-tab>
        <v-tab value="configuration">
          <ArchiveRestore :size="18" class="mr-2" />
          {{ t('firmware.tabs.configuration') }}
        </v-tab>
      </v-tabs>
      <v-divider />

      <v-window v-model="activeTab">
        <v-window-item value="online">
          <div class="pa-4 pa-sm-6">
            <div class="d-flex flex-column flex-sm-row align-sm-center justify-space-between ga-4 mb-5">
              <div>
                <h2 class="text-h6">{{ t('firmware.online.title') }}</h2>
                <p class="text-body-2 text-medium-emphasis">{{ t('firmware.online.subtitle') }}</p>
              </div>
              <v-btn
                variant="outlined"
                :loading="onlineUpdateLoading || (onlineUpdateBusy && onlineUpdate?.operation === 'check')"
                :disabled="onlineUpdateBusy"
                @click="$emit('onlineCheck')"
              >
                <template #prepend><RefreshCw :size="17" /></template>
                {{ t('firmware.actions.checkUpdates') }}
              </v-btn>
            </div>

            <v-row>
              <v-col cols="12" md="7">
                <v-list lines="two" density="comfortable">
                  <v-list-subheader>{{ t('firmware.online.components') }}</v-list-subheader>
                  <v-list-item :title="onlineCurrentP4" :subtitle="t('firmware.online.currentVersion')">
                    <template #prepend><v-avatar color="primary" variant="tonal"><Cpu :size="20" /></v-avatar></template>
                    <template #append>
                      <v-chip v-if="availableUpdate" size="small" :color="toneColor(availableUpdate.p4?.updateAvailable ? 'warning' : 'success')" variant="tonal">
                        {{ availableUpdate.p4?.updateAvailable ? availableUpdate.p4.version : t('firmware.online.upToDate') }}
                      </v-chip>
                    </template>
                  </v-list-item>
                  <v-list-item :title="onlineCurrentH2" :subtitle="t('firmware.online.currentVersion')">
                    <template #prepend><v-avatar color="secondary" variant="tonal"><Radio :size="20" /></v-avatar></template>
                    <template #append>
                      <v-chip v-if="availableUpdate" size="small" :color="toneColor(availableUpdate.h2?.updateAvailable ? 'warning' : 'success')" variant="tonal">
                        {{ availableUpdate.h2?.updateAvailable ? availableUpdate.h2.version : t('firmware.online.upToDate') }}
                      </v-chip>
                    </template>
                  </v-list-item>
                </v-list>

                <v-alert
                  v-if="!availableUpdate && !onlineUpdateBusy"
                  class="mt-4"
                  type="info"
                  variant="tonal"
                  :text="t('firmware.online.notChecked')"
                />
                <v-alert
                  v-else-if="availableUpdate?.releaseNotes"
                  class="mt-4"
                  type="info"
                  variant="tonal"
                  :title="availableUpdate.bundleVersion"
                  :text="availableUpdate.releaseNotes"
                />
              </v-col>

              <v-col cols="12" md="5">
                <v-form class="d-flex flex-column ga-3" @submit.prevent="saveOnlineSettings">
                  <v-select
                    v-model="updateChannel"
                    :items="channelItems"
                    :label="t('firmware.online.channel')"
                    :disabled="onlineUpdateBusy || onlineUpdateSaving"
                    @update:model-value="saveOnlineSettings"
                  />
                  <v-switch
                    v-model="automaticChecks"
                    color="primary"
                    :label="t('firmware.online.automaticChecks')"
                    :disabled="onlineUpdateBusy || onlineUpdateSaving"
                    hide-details
                    @update:model-value="saveOnlineSettings"
                  />
                  <p class="text-caption text-medium-emphasis">{{ t('firmware.online.automaticHint') }}</p>
                </v-form>
              </v-col>
            </v-row>

            <div v-if="onlineUpdateBusy" class="mt-5" aria-live="polite">
              <div class="d-flex justify-space-between text-body-2 mb-2">
                <span>{{ onlineUpdate?.message || t('firmware.online.working') }}</span>
                <span>{{ onlineUpdate?.progress || 0 }}%</span>
              </div>
              <v-progress-linear color="primary" rounded height="8" :model-value="onlineUpdate?.progress || 0" />
            </div>

            <v-alert v-if="onlineUpdateError || onlineUpdate?.error" class="mt-5" type="error" variant="tonal" :title="t('firmware.errors.onlineUpdate')" :text="onlineUpdateError || onlineUpdate?.error" role="alert" />
            <v-alert v-else-if="!onlineInstallSupported" class="mt-5" type="warning" variant="tonal" :text="onlineUpdate?.installBlocker || t('firmware.online.transportRequired')" />
            <v-alert v-else-if="onlineUpdate?.message && !onlineUpdateBusy" class="mt-5" type="success" variant="tonal" :text="onlineUpdate.message" />

            <div class="d-flex justify-end flex-wrap ga-2 mt-5">
              <v-btn
                v-if="advancedMode && availableUpdate"
                color="warning"
                variant="outlined"
                :disabled="onlineUpdateBusy || !onlineInstallSupported"
                :loading="onlineUpdateBusy && onlineUpdate?.operation === 'force_install'"
                @click="openOnlineInstallConfirmation(true)"
              >
                <template #prepend><RotateCcw :size="17" /></template>
                {{ t('firmware.actions.forceInstall') }}
              </v-btn>
              <v-btn
                color="primary"
                variant="flat"
                :disabled="!onlineUpdateAvailable || onlineUpdateBusy || !onlineInstallSupported"
                :loading="onlineUpdateBusy && onlineUpdate?.operation === 'install'"
                @click="openOnlineInstallConfirmation(false)"
              >
                <template #prepend><CloudDownload :size="17" /></template>
                {{ t('firmware.actions.installUpdate') }}
              </v-btn>
            </div>
          </div>
        </v-window-item>

        <v-window-item value="p4">
          <div class="pa-4 pa-sm-6">
            <v-list lines="two" density="comfortable">
              <v-list-item :title="p4Version" :subtitle="p4Summary">
                <template #prepend><v-avatar color="primary" variant="tonal"><Cpu :size="20" /></v-avatar></template>
                <template #append>
                  <v-chip size="small" :color="toneColor(p4StatePresentation.tone)" variant="tonal">
                    {{ p4StatePresentation.label }}
                  </v-chip>
                </template>
              </v-list-item>
              <v-list-item
                :title="ota?.next?.label || t('firmware.values.partitionUnavailable')"
                :subtitle="t('firmware.p4.nextPartition', { size: ota?.next ? formatBytes(ota.next.size) : '-' })"
              />
            </v-list>

            <v-divider class="my-5" />

            <v-form class="d-flex flex-column ga-4" @submit.prevent="openUploadConfirmation('p4')">
              <v-file-input
                :label="t('firmware.fields.p4Image')"
                accept=".bin,application/octet-stream"
                :disabled="uploading"
                show-size
                clearable
                @update:model-value="$emit('fileChange', $event)"
              />
              <div v-if="uploading || uploadProgress > 0" aria-live="polite">
                <div class="d-flex justify-space-between text-body-2 mb-2">
                  <span>{{ t('firmware.values.uploadProgress') }}</span>
                  <span>{{ uploadProgress }}%</span>
                </div>
                <v-progress-linear color="primary" rounded height="8" :model-value="uploadProgress" />
              </div>
              <v-alert v-if="uploadError" :title="t('firmware.errors.p4Upload')" :text="uploadError" type="error" variant="tonal" role="alert" />
              <div class="d-flex justify-end">
                <v-btn color="primary" variant="flat" type="submit" :disabled="!firmwareFile || uploading" :loading="uploading">
                  <template #prepend><Upload :size="17" /></template>
                  {{ t('firmware.actions.uploadP4') }}
                </v-btn>
              </div>
            </v-form>

            <v-expansion-panels v-if="advancedMode" class="mt-6" variant="accordion">
              <v-expansion-panel :title="t('firmware.technical.p4')">
                <v-expansion-panel-text>
                  <v-table density="compact">
                    <tbody>
                      <tr v-for="item in p4TechnicalItems" :key="item.label"><th scope="row">{{ item.label }}</th><td>{{ item.value }}</td></tr>
                    </tbody>
                  </v-table>
                  <JsonBlock v-if="debugMode" class="mt-4" :value="ota" :empty-text="t('firmware.values.noOtaStatus')" />
                </v-expansion-panel-text>
              </v-expansion-panel>
            </v-expansion-panels>
          </div>
        </v-window-item>

        <v-window-item value="h2">
          <div class="pa-4 pa-sm-6">
            <v-list lines="two" density="comfortable">
              <v-list-item :title="h2Version" :subtitle="h2Firmware.buildTimestamp || h2Status?.message || t('firmware.values.buildUnavailable')">
                <template #prepend><v-avatar color="secondary" variant="tonal"><Radio :size="20" /></v-avatar></template>
                <template #append>
                  <v-chip size="small" :color="toneColor(h2Reachable ? 'success' : 'warning')" variant="tonal">
                    {{ h2Reachable ? t('firmware.values.online') : t('firmware.values.offline') }}
                  </v-chip>
                </template>
              </v-list-item>
              <v-list-item :title="props.h2Link?.transport || '-'" :subtitle="t('firmware.h2.transport')">
                <template #append>
                  <v-chip size="small" :color="toneColor(h2FlashSupported ? 'success' : 'warning')" variant="tonal">
                    {{ h2FlashSupported ? t('firmware.values.ready') : t('firmware.values.pending') }}
                  </v-chip>
                </template>
              </v-list-item>
            </v-list>

            <v-alert class="my-5" :type="h2Readiness.type" :text="h2Readiness.text" variant="tonal" />

            <v-form class="d-flex flex-column ga-4" @submit.prevent="openUploadConfirmation('h2')">
              <v-file-input
                :label="t('firmware.fields.h2Image')"
                accept=".bin,application/octet-stream"
                :disabled="h2Uploading"
                show-size
                clearable
                @update:model-value="$emit('h2FileChange', $event)"
              />
              <v-table v-if="h2UploadTimingItems.length > 0" density="compact">
                <tbody>
                  <tr v-for="item in h2UploadTimingItems" :key="item.label"><th scope="row">{{ item.label }}</th><td>{{ item.value }}</td></tr>
                </tbody>
              </v-table>
              <div v-if="h2Uploading || h2UploadProgress > 0" aria-live="polite">
                <div class="d-flex justify-space-between text-body-2 mb-2">
                  <span>{{ t('firmware.values.uploadProgress') }}</span>
                  <span>{{ h2UploadProgress }}%</span>
                </div>
                <v-progress-linear color="primary" rounded height="8" :model-value="h2UploadProgress" />
              </div>
              <v-alert v-if="h2UploadError" :title="t('firmware.errors.h2Upload')" :text="h2UploadError" type="error" variant="tonal" role="alert" />
              <div class="d-flex justify-end">
                <v-btn
                  color="primary"
                  variant="flat"
                  type="submit"
                  :disabled="!canUploadH2Firmware"
                  :loading="h2Uploading"
                  :title="h2FlashBlocker || undefined"
                >
                  <template #prepend><Upload :size="17" /></template>
                  {{ t('firmware.actions.uploadH2') }}
                </v-btn>
              </div>
            </v-form>

            <v-expansion-panels v-if="advancedMode" class="mt-6" variant="accordion">
              <v-expansion-panel :title="t('firmware.technical.h2')">
                <v-expansion-panel-text>
                  <v-table density="compact">
                    <tbody>
                      <tr v-for="item in h2TechnicalItems" :key="item.label"><th scope="row">{{ item.label }}</th><td>{{ item.value }}</td></tr>
                    </tbody>
                  </v-table>
                </v-expansion-panel-text>
              </v-expansion-panel>
            </v-expansion-panels>
          </div>
        </v-window-item>

        <v-window-item value="configuration">
          <div class="pa-4 pa-sm-6">
            <section aria-labelledby="firmware-backup-heading">
              <h2 id="firmware-backup-heading" class="text-h6 mb-1">{{ t('firmware.configuration.backupTitle') }}</h2>
              <p class="text-body-2 text-medium-emphasis mb-4">{{ t('firmware.configuration.backupText') }}</p>
              <v-btn variant="outlined" :loading="backupLoading" :disabled="backupLoading || restoring" @click="$emit('backup')">
                <template #prepend><Download :size="17" /></template>
                {{ t('firmware.actions.downloadBackup') }}
              </v-btn>
              <v-alert v-if="backupError" class="mt-4" :title="t('firmware.errors.backup')" :text="backupError" type="error" variant="tonal" role="alert" />
            </section>

            <v-divider class="my-6" />

            <section aria-labelledby="firmware-restore-heading">
              <h2 id="firmware-restore-heading" class="text-h6 mb-1">{{ t('firmware.configuration.restoreTitle') }}</h2>
              <p class="text-body-2 text-medium-emphasis mb-4">{{ t('firmware.configuration.restoreText') }}</p>
              <v-form class="d-flex flex-column ga-4" @submit.prevent="restoreDialogOpen = Boolean(restoreFile)">
                <v-file-input
                  :label="t('firmware.fields.backupFile')"
                  accept="application/json,.json"
                  :disabled="restoring"
                  show-size
                  clearable
                  @update:model-value="updateRestoreFile"
                />
                <v-alert v-if="restoreError" :title="t('firmware.errors.restore')" :text="restoreError" type="error" variant="tonal" role="alert" />
                <div class="d-flex justify-end">
                  <v-btn color="primary" variant="flat" type="submit" :loading="restoring" :disabled="!restoreFile || restoring || backupLoading">
                    <template #prepend><ArchiveRestore :size="17" /></template>
                    {{ t('firmware.actions.restore') }}
                  </v-btn>
                </div>
              </v-form>
            </section>
          </div>
        </v-window-item>
      </v-window>
    </v-card>

    <v-dialog v-model="uploadDialogOpen" max-width="560" aria-labelledby="firmware-upload-dialog-title">
      <v-card>
        <v-card-title id="firmware-upload-dialog-title">{{ uploadDialogTitle }}</v-card-title>
        <v-card-text>
          <v-list lines="two" density="compact">
            <v-list-item :title="uploadDialogTargetLabel" :subtitle="t('firmware.uploadDialog.targetLabel')" />
            <v-list-item :title="selectedUploadFile?.name || '-'" :subtitle="t('firmware.uploadDialog.file', { size: formatBytes(selectedUploadFile?.size) })" />
          </v-list>
          <v-alert class="mt-4" type="warning" variant="tonal" :text="uploadDialogImpact" />
        </v-card-text>
        <v-card-actions>
          <v-spacer />
          <v-btn variant="text" @click="uploadDialogOpen = false">{{ t('firmware.actions.cancel') }}</v-btn>
          <v-btn color="primary" variant="flat" @click="confirmUpload">{{ t('firmware.actions.confirmUpload') }}</v-btn>
        </v-card-actions>
      </v-card>
    </v-dialog>

    <v-dialog v-model="onlineInstallDialogOpen" max-width="560" aria-labelledby="firmware-online-dialog-title">
      <v-card>
        <v-card-title id="firmware-online-dialog-title">
          {{ t(onlineInstallForced ? 'firmware.online.forceDialog.title' : 'firmware.online.installDialog.title') }}
        </v-card-title>
        <v-card-text>
          <p>{{ t(onlineInstallForced ? 'firmware.online.forceDialog.text' : 'firmware.online.installDialog.text', { version: availableUpdate?.bundleVersion || '-' }) }}</p>
          <v-alert
            class="mt-4"
            type="warning"
            variant="tonal"
            :text="t(onlineInstallForced ? 'firmware.online.forceDialog.impact' : 'firmware.online.installDialog.impact')"
          />
        </v-card-text>
        <v-card-actions>
          <v-spacer />
          <v-btn variant="text" @click="closeOnlineInstallConfirmation">{{ t('firmware.actions.cancel') }}</v-btn>
          <v-btn :color="onlineInstallForced ? 'warning' : 'primary'" variant="flat" @click="confirmOnlineInstall">
            {{ t(onlineInstallForced ? 'firmware.actions.forceInstall' : 'firmware.actions.installUpdate') }}
          </v-btn>
        </v-card-actions>
      </v-card>
    </v-dialog>

    <v-dialog v-model="restoreDialogOpen" max-width="560" aria-labelledby="firmware-restore-dialog-title">
      <v-card>
        <v-card-title id="firmware-restore-dialog-title">{{ t('firmware.restoreDialog.title') }}</v-card-title>
        <v-card-text>
          <p>{{ t('firmware.restoreDialog.text') }}</p>
          <v-list class="mt-3" density="compact">
            <v-list-item :title="restoreFile?.name || '-'" :subtitle="t('firmware.uploadDialog.file', { size: formatBytes(restoreFile?.size) })" />
          </v-list>
        </v-card-text>
        <v-card-actions>
          <v-spacer />
          <v-btn variant="text" @click="restoreDialogOpen = false">{{ t('firmware.actions.cancel') }}</v-btn>
          <v-btn color="warning" variant="flat" @click="confirmRestore">{{ t('firmware.actions.confirmRestore') }}</v-btn>
        </v-card-actions>
      </v-card>
    </v-dialog>
  </div>
</template>

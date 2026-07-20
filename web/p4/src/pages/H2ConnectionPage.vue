<script setup>
import { computed, ref, watch } from 'vue'
import { useI18n } from 'vue-i18n'
import {
  EllipsisVertical,
  Radio,
  RefreshCcw,
  RefreshCw,
  RotateCcw,
  Save,
  Search,
  Undo2,
  Unplug,
  Usb,
} from '@lucide/vue'
import BridgeStatusList from '../components/ui/BridgeStatusList.vue'
import JsonBlock from '../components/ui/JsonBlock.vue'
import PageHeader from '../components/ui/PageHeader.vue'
import { useBridgeStatus } from '../composables/useBridgeStatus'
import { useUnsavedChanges } from '../composables/useUnsavedChanges'
import { toneColor } from '../utils/vuetifyTone'

const fallbackTransports = [
  {
    id: 'uart_gpio',
    label: 'Wiring / UART + GPIO',
    description: 'P4 UART TX/RX runtime link; H2 BOOT/RESET are optional recovery lines.',
    p4UsbMode: 'device_serial_jtag',
    requiresRestart: true,
    firmwareFlashSupported: true,
  },
  {
    id: 'usb_serial_jtag',
    label: 'USB-C / USB Serial-JTAG',
    description: 'P4 USB host connected to H2 USB Serial/JTAG device.',
    p4UsbMode: 'host_h2_serial_jtag',
    requiresRestart: true,
    firmwareFlashSupported: false,
  },
]

const props = defineProps({
  health: { type: Object, default: null },
  config: { type: Object, default: null },
  h2Link: { type: Object, default: null },
  h2Status: { type: Object, default: null },
  uiMode: { type: String, default: 'standard' },
  saving: { type: Boolean, default: false },
  restarting: { type: Boolean, default: false },
  saveError: { type: String, default: '' },
  restartError: { type: String, default: '' },
  h2Restarting: { type: Boolean, default: false },
  h2RestartError: { type: String, default: '' },
  h2StatusError: { type: String, default: '' },
  h2StatusLoading: { type: Boolean, default: false },
  zigbeePairing: { type: Boolean, default: false },
  zigbeePairError: { type: String, default: '' },
  h2ZigbeeScanning: { type: Boolean, default: false },
  h2ZigbeeScanError: { type: String, default: '' },
  zigbeeNetworkAction: { type: String, default: '' },
  zigbeeNetworkActionError: { type: String, default: '' },
  usbDevices: { type: Object, default: null },
  usbDevicesError: { type: String, default: '' },
  usbDevicesLoading: { type: Boolean, default: false },
})

const emit = defineEmits({
  save: (transport) => typeof transport === 'string' && transport.length > 0,
  restart: null,
  restartH2: null,
  startZigbeePairing: null,
  startH2ZigbeeScan: null,
  disconnectZigbeeNetwork: null,
  reconnectZigbeeNetwork: null,
  refreshH2Status: null,
  refreshUsbDevices: null,
})

const { t } = useI18n({ useScope: 'global' })
const selectedTransport = ref(fallbackTransports[0].id)
const advancedPanels = ref(null)
const disconnectDialogOpen = ref(false)

const advancedMode = computed(() => props.uiMode !== 'standard')
const debugMode = computed(() => props.uiMode === 'debug')
const supportedTransports = computed(() => {
  const transports = props.h2Link?.supportedTransports
  return Array.isArray(transports) && transports.length > 0 ? transports : fallbackTransports
})
const transportOptions = computed(() => supportedTransports.value.map((transport) => ({
  title: transport.label,
  value: transport.id,
  props: { subtitle: transport.description || transport.id },
})))
const currentTransportId = computed(() => props.h2Link?.transport ?? fallbackTransports[0].id)
const activeTransportId = computed(() => props.h2Link?.activeTransport ?? currentTransportId.value)
const currentTransport = computed(() => findTransport(currentTransportId.value))
const selectedTransportDescriptor = computed(() => findTransport(selectedTransport.value))
const activeLabel = computed(() => (
  activeTransportId.value === 'pending_restart'
    ? t('connections.transport.pendingRestart')
    : findTransport(activeTransportId.value).label
))
const isDirty = computed(() => selectedTransport.value !== currentTransportId.value)
const restartPending = computed(() => Boolean(props.h2Link?.requiresRestart))
const flashSupported = computed(() => Boolean(props.h2Link?.firmwareFlashSupported))
const { discardChanges } = useUnsavedChanges({
  id: 'h2-transport',
  label: 'H2 transport',
  isDirty,
  onDiscard: resetTransport,
})

const h2Reachable = computed(() => Boolean(props.h2Status?.reachable))
const h2StatusMessage = computed(() => props.h2Status?.message ?? t('connections.h2.noStatus'))
const h2Firmware = computed(() => props.h2Status?.firmware ?? {})
const h2Ota = computed(() => props.h2Status?.ota ?? {})
const h2EndpointConfig = computed(() => props.h2Status?.endpointConfig ?? {})
const h2Zigbee = computed(() => props.h2Status?.zigbee ?? {})
const h2UptimeLabel = computed(() => formatDuration(props.h2Status?.uptimeMs))
const h2OtaLabel = computed(() => (
  h2Ota.value.active
    ? `${h2Ota.value.written ?? 0} / ${h2Ota.value.expectedSize ?? 0} bytes`
    : t('connections.h2.otaIdle')
))
const canRestartH2 = computed(() => h2Reachable.value && !h2Ota.value.active && !props.h2Restarting)

const { statusItems } = useBridgeStatus(props)
const connectionStatusItems = computed(() => statusItems.value.filter((item) => ['h2', 'zigbee'].includes(item.id)))

const zigbeeRoleLabel = computed(() => h2Zigbee.value.role || t('bridgeStatus.values.unknown'))
const zigbeeRuntimeLabel = computed(() => {
  if (!h2Reachable.value) {
    return t('bridgeStatus.values.offline')
  }
  if (h2Zigbee.value.pairingActive) {
    return t('connections.zigbee.runtimePairing', { duration: formatDuration(zigbeePairingRemainingSeconds.value * 1000) })
  }
  if (h2Zigbee.value.pairingRequested) {
    return t('connections.zigbee.runtimeQueued')
  }
  if (h2Zigbee.value.restartRequired) {
    return t('bridgeStatus.values.restartRequired')
  }
  if (h2Zigbee.value.waitingForConfig) {
    return t('bridgeStatus.values.waitingForMapping')
  }
  if (h2Zigbee.value.started) {
    return h2Zigbee.value.joined ? t('connections.zigbee.joined') : t('bridgeStatus.values.readyToPair')
  }
  return t('bridgeStatus.values.notStarted')
})
const zigbeeActiveEndpointLabel = computed(() => {
  const endpoint = Number(h2Zigbee.value.activeEndpoint)
  return Number.isFinite(endpoint) && endpoint > 0 ? endpoint : '-'
})
const zigbeePairingWindowSeconds = computed(() => {
  const windowSeconds = Number(h2Zigbee.value.pairingWindowSeconds)
  return Number.isFinite(windowSeconds) && windowSeconds > 0 ? windowSeconds : 180
})
const zigbeePairingRemainingSeconds = computed(() => {
  const remainingSeconds = Number(h2Zigbee.value.pairingRemainingSeconds)
  return Number.isFinite(remainingSeconds) && remainingSeconds > 0 ? remainingSeconds : 0
})
const zigbeePairingRemainingLabel = computed(() => {
  if (h2Zigbee.value.pairingActive) {
    return t('connections.zigbee.remaining', { duration: formatDuration(zigbeePairingRemainingSeconds.value * 1000) })
  }
  if (h2Zigbee.value.pairingRequested) {
    return t('connections.zigbee.queued')
  }
  return t('connections.zigbee.closed')
})
const zigbeeNetworkLabel = computed(() => {
  const panId = Number(h2Zigbee.value.panId)
  const channel = Number(h2Zigbee.value.channel)
  const shortAddress = Number(h2Zigbee.value.shortAddress)
  if (!Number.isFinite(panId) || panId <= 0 || !Number.isFinite(channel) || channel <= 0) {
    return '-'
  }
  return `PAN ${formatHex16(panId)} / ch ${channel} / ${formatHex16(shortAddress)}`
})
const zigbeeLastSignalLabel = computed(() => (
  `${h2Zigbee.value.lastSignalName || t('connections.common.none')} / ${h2Zigbee.value.lastStatusName || t('connections.common.none')}`
))
const h2ZigbeeScan = computed(() => h2Zigbee.value.scan ?? {})
const h2ZigbeeScanNetworks = computed(() => (
  Array.isArray(h2ZigbeeScan.value.networks) ? h2ZigbeeScan.value.networks : []
))
const h2ZigbeeScanActive = computed(() => Boolean(h2ZigbeeScan.value.active))
const h2ZigbeeScanStatusLabel = computed(() => (
  h2ZigbeeScanActive.value
    ? t('connections.scan.running')
    : h2ZigbeeScan.value.statusName || t('connections.scan.notScanned')
))

const canStartZigbeePairing = computed(() => (
  h2Reachable.value
  && h2Zigbee.value.started
  && !h2Zigbee.value.joined
  && !h2Zigbee.value.restartRequired
  && !h2Zigbee.value.waitingForConfig
  && !h2Zigbee.value.pairingRequested
  && !h2Zigbee.value.pairingActive
  && !props.zigbeePairing
  && !h2Ota.value.active
))
const canStartH2ZigbeeScan = computed(() => (
  h2Reachable.value
  && h2Zigbee.value.started
  && !h2Zigbee.value.restartRequired
  && !h2Zigbee.value.waitingForConfig
  && !h2Zigbee.value.pairingRequested
  && !h2Zigbee.value.pairingActive
  && !props.zigbeePairing
  && !props.h2ZigbeeScanning
  && !h2ZigbeeScanActive.value
  && !h2Ota.value.active
))
const zigbeeNetworkActionBusy = computed(() => Boolean(props.zigbeeNetworkAction))
const canDisconnectZigbeeNetwork = computed(() => (
  h2Reachable.value
  && h2Zigbee.value.started
  && h2Zigbee.value.joined
  && !h2Zigbee.value.pairingRequested
  && !h2Zigbee.value.pairingActive
  && !props.zigbeePairing
  && !props.h2ZigbeeScanning
  && !zigbeeNetworkActionBusy.value
  && !h2Ota.value.active
))
const canReconnectZigbeeNetwork = computed(() => (
  h2Reachable.value
  && h2Zigbee.value.started
  && !h2Zigbee.value.restartRequired
  && !h2Zigbee.value.waitingForConfig
  && !h2Zigbee.value.pairingRequested
  && !h2Zigbee.value.pairingActive
  && !props.zigbeePairing
  && !props.h2ZigbeeScanning
  && !zigbeeNetworkActionBusy.value
  && !h2Ota.value.active
))

const primaryZigbeeAction = computed(() => {
  if (h2Zigbee.value.restartRequired) {
    return {
      id: 'restart',
      label: t('connections.actions.restartH2'),
      detail: t('connections.actions.restartDetail'),
      icon: RotateCcw,
      disabled: !canRestartH2.value,
      loading: props.h2Restarting,
    }
  }
  if (!h2Zigbee.value.joined) {
    return {
      id: 'pair',
      label: t('connections.actions.pair'),
      detail: t('connections.actions.pairDetail'),
      icon: Radio,
      disabled: !canStartZigbeePairing.value,
      loading: props.zigbeePairing,
    }
  }
  return {
    id: 'rejoin',
    label: t('connections.actions.reannounce'),
    detail: t('connections.actions.reannounceDetail'),
    icon: RefreshCcw,
    disabled: !canReconnectZigbeeNetwork.value,
    loading: props.zigbeeNetworkAction === 'rejoin',
  }
})
const zigbeeActionTitle = computed(() => {
  if (h2Zigbee.value.restartRequired) {
    return t('connections.recommended.restart')
  }
  if (h2Zigbee.value.waitingForConfig) {
    return t('connections.recommended.mapping')
  }
  if (h2Zigbee.value.pairingActive || h2Zigbee.value.pairingRequested) {
    return t('connections.recommended.pairing')
  }
  if (h2Zigbee.value.joined) {
    return t('connections.recommended.joined')
  }
  if (h2Zigbee.value.started) {
    return t('connections.recommended.ready')
  }
  return h2Reachable.value ? t('connections.recommended.notStarted') : t('connections.recommended.offline')
})
const zigbeeActionDetail = computed(() => {
  if (h2Zigbee.value.pairingActive || h2Zigbee.value.pairingRequested) {
    return zigbeePairingRemainingLabel.value
  }
  if (primaryZigbeeAction.value.disabled && h2Zigbee.value.lastEvent) {
    return h2Zigbee.value.lastEvent
  }
  return primaryZigbeeAction.value.detail || h2StatusMessage.value
})

const zigbeeDetailItems = computed(() => [
  { label: t('connections.zigbeeDetails.role'), value: zigbeeRoleLabel.value },
  { label: t('connections.zigbeeDetails.stack'), value: zigbeeRuntimeLabel.value },
  { label: t('connections.zigbeeDetails.syncedEndpoints'), value: h2EndpointConfig.value.count ?? 0 },
  { label: t('connections.zigbeeDetails.activeEndpoint'), value: zigbeeActiveEndpointLabel.value },
  { label: t('connections.zigbeeDetails.commands'), value: h2Zigbee.value.commandsReceived ?? 0 },
  { label: t('connections.zigbeeDetails.pairWindow'), value: formatDuration(zigbeePairingWindowSeconds.value * 1000) },
  { label: t('connections.zigbeeDetails.pairState'), value: zigbeePairingRemainingLabel.value },
  { label: t('connections.zigbeeDetails.factoryNew'), value: boolLabel(h2Zigbee.value.factoryNew) },
  { label: t('connections.zigbeeDetails.network'), value: zigbeeNetworkLabel.value },
  { label: t('connections.zigbeeDetails.lastSignal'), value: zigbeeLastSignalLabel.value },
  { label: t('connections.zigbeeDetails.lastEvent'), value: h2Zigbee.value.lastEvent || '-' },
  { label: t('connections.zigbeeDetails.scan'), value: h2ZigbeeScanStatusLabel.value },
])
const h2RuntimeItems = computed(() => [
  { label: t('connections.h2Details.firmware'), value: h2Firmware.value.name || '-' },
  { label: t('connections.h2Details.version'), value: h2Firmware.value.version || '-' },
  { label: t('connections.h2Details.build'), value: h2Firmware.value.buildTimestamp || '-' },
  { label: t('connections.h2Details.idf'), value: h2Firmware.value.idf || '-' },
  { label: t('connections.h2Details.uptime'), value: h2UptimeLabel.value },
  { label: t('connections.h2Details.ota'), value: h2OtaLabel.value },
  { label: t('connections.h2Details.endpointConfig'), value: `${h2EndpointConfig.value.count ?? 0} / rev ${h2EndpointConfig.value.revision ?? 0}` },
  { label: t('connections.h2Details.uartBaud'), value: uartBaudLabel.value },
])
const transportDetailItems = computed(() => [
  { label: t('connections.transport.active'), value: activeLabel.value },
  { label: t('connections.transport.stored'), value: currentTransport.value.label },
  { label: t('connections.transport.selected'), value: selectedTransportDescriptor.value.label },
  { label: t('connections.transport.usbMode'), value: props.h2Link?.p4UsbMode ?? selectedTransportDescriptor.value.p4UsbMode },
  { label: t('connections.transport.uartPins'), value: uartPinLabel.value },
  { label: t('connections.transport.uartBaud'), value: uartBaudLabel.value },
])

const usbDeviceList = computed(() => (Array.isArray(props.usbDevices?.devices) ? props.usbDevices.devices : []))
const usbHostInstalled = computed(() => Boolean(props.usbDevices?.hostInstalled))
const usbDevicesMessage = computed(() => props.usbDevices?.message ?? t('connections.usb.noDevices'))
const reportedH2UartBaud = computed(() => {
  const baud = props.h2Status?.uart?.activeBaud ?? props.h2Link?.uart?.activeBaud ?? props.h2Link?.uart?.baud
  return Number.isFinite(baud) && baud > 0 ? baud : 0
})
const uartBaudLabel = computed(() => (
  reportedH2UartBaud.value > 0 ? `${reportedH2UartBaud.value} baud` : t('connections.common.notReported')
))
const uartPinLabel = computed(() => {
  const uart = props.h2Link?.uart
  return uart ? `TX GPIO${uart.txGpio} / RX GPIO${uart.rxGpio}` : t('connections.common.notReported')
})

watch(currentTransportId, resetTransport, { immediate: true })

function findTransport(id) {
  return supportedTransports.value.find((transport) => transport.id === id) ?? {
    id,
    label: id || '-',
    description: '',
    p4UsbMode: '-',
    firmwareFlashSupported: false,
  }
}

function resetTransport(transport = currentTransportId.value) {
  selectedTransport.value = transport
}

function saveTransport() {
  if (isDirty.value) {
    emit('save', selectedTransport.value)
  }
}

function runPrimaryZigbeeAction() {
  const action = primaryZigbeeAction.value
  if (!action || action.disabled) {
    return
  }
  if (action.id === 'restart') {
    emit('restartH2')
  } else if (action.id === 'pair') {
    emit('startZigbeePairing')
  } else {
    emit('reconnectZigbeeNetwork')
  }
}

function confirmDisconnect() {
  disconnectDialogOpen.value = false
  emit('disconnectZigbeeNetwork')
}

function formatDuration(value) {
  if (!Number.isFinite(value) || value <= 0) {
    return '-'
  }
  const totalSeconds = Math.floor(value / 1000)
  const days = Math.floor(totalSeconds / 86400)
  const hours = Math.floor((totalSeconds % 86400) / 3600)
  const minutes = Math.floor((totalSeconds % 3600) / 60)
  const seconds = totalSeconds % 60
  if (days > 0) return `${days}d ${hours}h`
  if (hours > 0) return `${hours}h ${minutes}m`
  if (minutes > 0) return `${minutes}m ${seconds}s`
  return `${seconds}s`
}

function formatHex16(value) {
  return Number.isFinite(value) && value >= 0
    ? `0x${Math.trunc(value).toString(16).padStart(4, '0')}`
    : '0x0000'
}

function boolLabel(value) {
  return value ? t('connections.common.yes') : t('connections.common.no')
}

function usbDeviceTitle(device) {
  return device.product || device.manufacturer || t('connections.usb.addressTitle', { address: device.address ?? '-' })
}

function usbVidPid(device) {
  return device.vid && device.pid ? `${device.vid}:${device.pid}` : device.openError || '-'
}
</script>

<template>
  <div class="d-flex flex-column ga-6">
    <PageHeader :title="t('connections.title')" :subtitle="t('connections.subtitle')" />

    <v-alert v-if="h2StatusError" :title="t('connections.errors.status')" :text="h2StatusError" type="error" variant="tonal" role="alert">
      <template #append>
        <v-btn variant="text" :loading="h2StatusLoading" :disabled="h2StatusLoading" @click="$emit('refreshH2Status')">
          {{ t('connections.actions.retry') }}
        </v-btn>
      </template>
    </v-alert>
    <v-alert v-if="h2RestartError" :title="t('connections.errors.h2Restart')" :text="h2RestartError" type="error" variant="tonal" role="alert" />
    <v-alert v-if="zigbeePairError" :title="t('connections.errors.pairing')" :text="zigbeePairError" type="error" variant="tonal" role="alert" />
    <v-alert v-if="zigbeeNetworkActionError" :title="t('connections.errors.networkAction')" :text="zigbeeNetworkActionError" type="error" variant="tonal" role="alert" />

    <v-skeleton-loader v-if="h2StatusLoading && !h2Status" type="list-item-avatar-two-line@2" :aria-label="t('connections.h2.loading')" />
    <v-card v-else>
      <v-card-item>
        <v-card-title>{{ t('connections.status.title') }}</v-card-title>
      </v-card-item>
      <BridgeStatusList :items="connectionStatusItems" :aria-label="t('connections.status.title')" />
    </v-card>

    <v-card>
      <v-card-item>
        <template #prepend>
          <v-avatar :color="toneColor(h2Zigbee.joined ? 'success' : 'warning')" variant="tonal" size="48">
            <Radio :size="24" />
          </v-avatar>
        </template>
        <div class="text-overline">{{ t('connections.recommended.label') }}</div>
        <v-card-title>{{ zigbeeActionTitle }}</v-card-title>
        <v-card-subtitle>{{ zigbeeActionDetail }}</v-card-subtitle>
        <template #append>
          <v-menu v-if="h2Zigbee.joined">
            <template #activator="{ props: menuProps }">
              <v-btn
                v-bind="menuProps"
                icon
                variant="text"
                :aria-label="t('connections.actions.more')"
                :title="t('connections.actions.more')"
              >
                <EllipsisVertical :size="20" />
              </v-btn>
            </template>
            <v-list>
              <v-list-item
                :title="t('connections.actions.disconnect')"
                :subtitle="t('connections.actions.disconnectDetail')"
                :disabled="!canDisconnectZigbeeNetwork"
                @click="disconnectDialogOpen = true"
              >
                <template #prepend>
                  <Unplug :size="18" />
                </template>
              </v-list-item>
            </v-list>
          </v-menu>
        </template>
      </v-card-item>
      <v-card-actions class="px-4 pb-4">
        <v-spacer />
        <v-btn
          color="primary"
          variant="flat"
          :disabled="primaryZigbeeAction.disabled"
          :loading="primaryZigbeeAction.loading"
          @click="runPrimaryZigbeeAction"
        >
          <template #prepend>
            <component :is="primaryZigbeeAction.icon" :size="17" />
          </template>
          {{ primaryZigbeeAction.label }}
        </v-btn>
      </v-card-actions>
    </v-card>

    <v-expansion-panels v-if="advancedMode" v-model="advancedPanels" variant="accordion">
      <v-expansion-panel value="transport">
        <v-expansion-panel-title>{{ t('connections.transport.title') }}</v-expansion-panel-title>
        <v-expansion-panel-text>
          <v-form @submit.prevent="saveTransport">
            <v-select
              v-model="selectedTransport"
              :label="t('connections.transport.field')"
              :items="transportOptions"
              :hint="selectedTransportDescriptor.description"
              persistent-hint
              :disabled="saving"
            />

            <v-table class="mt-4" density="compact">
              <tbody>
                <tr v-for="item in transportDetailItems" :key="item.label">
                  <th scope="row">{{ item.label }}</th>
                  <td>{{ item.value }}</td>
                </tr>
              </tbody>
            </v-table>

            <div class="d-flex flex-wrap ga-2 mt-4">
              <v-chip :color="toneColor(restartPending || isDirty ? 'warning' : 'success')" size="small" variant="tonal">
                {{ restartPending ? t('connections.transport.restartPending') : isDirty ? t('connections.transport.unsaved') : t('connections.transport.activeStatus') }}
              </v-chip>
              <v-chip :color="toneColor(flashSupported ? 'success' : 'warning')" size="small" variant="tonal">
                {{ flashSupported ? t('connections.transport.flasherReady') : t('connections.transport.flasherUnavailable') }}
              </v-chip>
            </div>

            <v-alert v-if="saveError" class="mt-4" :title="t('connections.errors.save')" :text="saveError" type="error" variant="tonal" role="alert" />
            <v-alert v-if="restartError" class="mt-4" :title="t('connections.errors.p4Restart')" :text="restartError" type="error" variant="tonal" role="alert" />
            <v-alert v-if="restartPending" class="mt-4" type="warning" variant="tonal" :text="t('connections.transport.restartText')">
              <template #append>
                <v-btn variant="text" :loading="restarting" :disabled="restarting" @click="$emit('restart')">
                  {{ t('connections.actions.restartP4') }}
                </v-btn>
              </template>
            </v-alert>

            <div class="d-flex flex-wrap justify-end ga-2 mt-4">
              <v-btn variant="text" :disabled="!isDirty || saving" @click="discardChanges">
                <template #prepend><Undo2 :size="17" /></template>
                {{ t('connections.actions.discard') }}
              </v-btn>
              <v-btn type="submit" color="primary" variant="flat" :disabled="!isDirty || saving" :loading="saving">
                <template #prepend><Save :size="17" /></template>
                {{ t('connections.actions.save') }}
              </v-btn>
            </div>
          </v-form>
        </v-expansion-panel-text>
      </v-expansion-panel>

      <v-expansion-panel value="zigbee">
        <v-expansion-panel-title>{{ t('connections.zigbeeDetails.title') }}</v-expansion-panel-title>
        <v-expansion-panel-text>
          <div class="d-flex flex-wrap ga-2 mb-4">
            <v-btn
              variant="outlined"
              :disabled="!canReconnectZigbeeNetwork"
              :loading="zigbeeNetworkAction === 'rejoin'"
              @click="$emit('reconnectZigbeeNetwork')"
            >
              <template #prepend><RefreshCcw :size="17" /></template>
              {{ h2Zigbee.joined ? t('connections.actions.reannounce') : t('connections.actions.reconnect') }}
            </v-btn>
            <v-btn
              variant="outlined"
              :disabled="!canStartH2ZigbeeScan"
              :loading="h2ZigbeeScanning || h2ZigbeeScanActive"
              @click="$emit('startH2ZigbeeScan')"
            >
              <template #prepend><Search :size="17" /></template>
              {{ t('connections.actions.scan') }}
            </v-btn>
          </div>

          <v-alert v-if="h2ZigbeeScanError" class="mb-4" :title="t('connections.errors.scan')" :text="h2ZigbeeScanError" type="error" variant="tonal" role="alert" />
          <v-table density="compact">
            <tbody>
              <tr v-for="item in zigbeeDetailItems" :key="item.label">
                <th scope="row">{{ item.label }}</th>
                <td>{{ item.value }}</td>
              </tr>
            </tbody>
          </v-table>

          <v-table v-if="h2ZigbeeScanNetworks.length > 0" class="mt-4" density="compact">
            <thead>
              <tr>
                <th>{{ t('connections.scan.pan') }}</th>
                <th>{{ t('connections.scan.extendedPan') }}</th>
                <th>{{ t('connections.scan.channel') }}</th>
                <th>{{ t('connections.scan.permit') }}</th>
                <th>{{ t('connections.scan.capacity') }}</th>
              </tr>
            </thead>
            <tbody>
              <tr v-for="network in h2ZigbeeScanNetworks" :key="`${network.extendedPanId || network.panIdHex}-${network.channel}`">
                <td>{{ network.panIdHex || formatHex16(network.panId) }}</td>
                <td>{{ network.extendedPanId || '-' }}</td>
                <td>{{ network.channel ?? '-' }}</td>
                <td>{{ boolLabel(network.permitJoining) }}</td>
                <td>{{ boolLabel(network.routerCapacity) }} / {{ boolLabel(network.endDeviceCapacity) }}</td>
              </tr>
            </tbody>
          </v-table>
        </v-expansion-panel-text>
      </v-expansion-panel>

      <v-expansion-panel value="runtime">
        <v-expansion-panel-title>{{ t('connections.h2Details.title') }}</v-expansion-panel-title>
        <v-expansion-panel-text>
          <v-alert v-if="!h2Reachable" class="mb-4" type="warning" variant="tonal" :text="h2StatusMessage" />
          <v-table density="compact">
            <tbody>
              <tr v-for="item in h2RuntimeItems" :key="item.label">
                <th scope="row">{{ item.label }}</th>
                <td>{{ item.value }}</td>
              </tr>
            </tbody>
          </v-table>
        </v-expansion-panel-text>
      </v-expansion-panel>
    </v-expansion-panels>

    <template v-if="debugMode">
      <v-card>
        <v-card-item>
          <template #prepend>
            <v-avatar color="secondary" variant="tonal" size="42"><Usb :size="21" /></v-avatar>
          </template>
          <v-card-title>{{ t('connections.usb.title') }}</v-card-title>
          <v-card-subtitle>{{ t('connections.usb.subtitle') }}</v-card-subtitle>
          <template #append>
            <v-btn icon variant="text" :loading="usbDevicesLoading" :disabled="usbDevicesLoading" :aria-label="t('connections.usb.refresh')" @click="$emit('refreshUsbDevices')">
              <RefreshCw :size="18" :class="{ 'is-spinning': usbDevicesLoading }" />
            </v-btn>
          </template>
        </v-card-item>
        <v-card-text>
          <v-alert v-if="usbDevicesError" :title="t('connections.errors.usb')" :text="usbDevicesError" type="error" variant="tonal" role="alert" />
          <v-empty-state v-else-if="!usbHostInstalled || usbDeviceList.length === 0" :title="t('connections.usb.noDevices')" :text="usbDevicesMessage" />
          <v-table v-else density="compact">
            <thead>
              <tr>
                <th>{{ t('connections.usb.device') }}</th>
                <th>VID:PID</th>
                <th>{{ t('connections.usb.address') }}</th>
                <th>{{ t('connections.usb.interfaces') }}</th>
                <th>{{ t('connections.usb.serial') }}</th>
              </tr>
            </thead>
            <tbody>
              <tr v-for="device in usbDeviceList" :key="device.address">
                <td>{{ usbDeviceTitle(device) }}</td>
                <td>{{ usbVidPid(device) }}</td>
                <td>{{ device.address ?? '-' }}</td>
                <td>{{ device.numInterfaces ?? '-' }}</td>
                <td>{{ device.serialNumber || '-' }}</td>
              </tr>
            </tbody>
          </v-table>
        </v-card-text>
      </v-card>

      <v-row no-gutters>
        <v-col cols="12" lg="6" class="debug-raw-column pb-3 pb-lg-0 pr-lg-2">
          <v-card class="debug-raw-surface h-100">
            <v-card-item><v-card-title>{{ t('connections.debug.rawLink') }}</v-card-title></v-card-item>
            <v-card-text class="debug-raw-content"><JsonBlock :value="h2Link" :empty-text="t('connections.debug.noLink')" /></v-card-text>
          </v-card>
        </v-col>
        <v-col cols="12" lg="6" class="debug-raw-column pt-3 pt-lg-0 pl-lg-2">
          <v-card class="debug-raw-surface h-100">
            <v-card-item><v-card-title>{{ t('connections.debug.rawRuntime') }}</v-card-title></v-card-item>
            <v-card-text class="debug-raw-content"><JsonBlock :value="h2Status" :empty-text="t('connections.debug.noRuntime')" /></v-card-text>
          </v-card>
        </v-col>
      </v-row>
    </template>

    <v-dialog v-model="disconnectDialogOpen" max-width="520" aria-labelledby="zigbee-disconnect-title">
      <v-card>
        <v-card-title id="zigbee-disconnect-title">{{ t('connections.disconnect.title') }}</v-card-title>
        <v-card-text>{{ t('connections.disconnect.text') }}</v-card-text>
        <v-card-actions>
          <v-spacer />
          <v-btn variant="text" @click="disconnectDialogOpen = false">{{ t('connections.actions.cancel') }}</v-btn>
          <v-btn color="error" variant="flat" :loading="zigbeeNetworkAction === 'leave'" @click="confirmDisconnect">
            {{ t('connections.actions.disconnect') }}
          </v-btn>
        </v-card-actions>
      </v-card>
    </v-dialog>
  </div>
</template>

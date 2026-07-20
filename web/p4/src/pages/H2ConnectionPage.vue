<script setup>
import { computed, ref, watch } from 'vue'
import { Radio, RefreshCcw, RefreshCw, RotateCcw, Save, Search, Unplug } from '@lucide/vue'
import JsonBlock from '../components/ui/JsonBlock.vue'
import PageHeader from '../components/ui/PageHeader.vue'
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
  health: {
    type: Object,
    default: null,
  },
  config: {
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
  uiMode: {
    type: String,
    default: 'standard',
  },
  saving: {
    type: Boolean,
    default: false,
  },
  restarting: {
    type: Boolean,
    default: false,
  },
  saveError: {
    type: String,
    default: '',
  },
  saveMessage: {
    type: String,
    default: '',
  },
  restartError: {
    type: String,
    default: '',
  },
  restartMessage: {
    type: String,
    default: '',
  },
  h2Restarting: {
    type: Boolean,
    default: false,
  },
  h2RestartError: {
    type: String,
    default: '',
  },
  h2RestartMessage: {
    type: String,
    default: '',
  },
  h2StatusError: {
    type: String,
    default: '',
  },
  h2StatusLoading: {
    type: Boolean,
    default: false,
  },
  zigbeePairing: {
    type: Boolean,
    default: false,
  },
  zigbeePairError: {
    type: String,
    default: '',
  },
  zigbeePairMessage: {
    type: String,
    default: '',
  },
  h2ZigbeeScanning: {
    type: Boolean,
    default: false,
  },
  h2ZigbeeScanError: {
    type: String,
    default: '',
  },
  h2ZigbeeScanMessage: {
    type: String,
    default: '',
  },
  zigbeeNetworkAction: {
    type: String,
    default: '',
  },
  zigbeeNetworkActionError: {
    type: String,
    default: '',
  },
  zigbeeNetworkActionMessage: {
    type: String,
    default: '',
  },
  usbDevices: {
    type: Object,
    default: null,
  },
  usbDevicesError: {
    type: String,
    default: '',
  },
  usbDevicesLoading: {
    type: Boolean,
    default: false,
  },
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

const selectedTransport = ref(fallbackTransports[0].id)

const debugMode = computed(() => props.uiMode === 'debug')
const supportedTransports = computed(() => {
  const transports = props.h2Link?.supportedTransports
  return Array.isArray(transports) && transports.length > 0 ? transports : fallbackTransports
})
const currentTransportId = computed(() => props.h2Link?.transport ?? fallbackTransports[0].id)
const activeTransportId = computed(() => props.h2Link?.activeTransport ?? currentTransportId.value)
const currentTransport = computed(() =>
  supportedTransports.value.find((transport) => transport.id === currentTransportId.value) ?? {
    id: currentTransportId.value,
    label: currentTransportId.value,
    description: '',
    requiresRestart: Boolean(props.h2Link?.requiresRestart),
    firmwareFlashSupported: false,
  },
)
const selectedTransportDescriptor = computed(() =>
  supportedTransports.value.find((transport) => transport.id === selectedTransport.value) ?? currentTransport.value,
)
const activeLabel = computed(() => {
  if (activeTransportId.value === 'pending_restart') {
    return 'Pending restart'
  }

  return (
    supportedTransports.value.find((transport) => transport.id === activeTransportId.value)?.label ??
    activeTransportId.value
  )
})
const isDirty = computed(() => selectedTransport.value !== currentTransportId.value)
const restartPending = computed(() => Boolean(props.h2Link?.requiresRestart))
const statusLabel = computed(() => {
  if (isDirty.value) {
    return 'restart after save'
  }

  return restartPending.value ? 'restart pending' : 'active'
})
const statusTone = computed(() => (restartPending.value || isDirty.value ? 'warning' : 'success'))
const flashSupported = computed(() => Boolean(props.h2Link?.firmwareFlashSupported))
const h2Reachable = computed(() => Boolean(props.h2Status?.reachable))
const h2StatusLabel = computed(() => (h2Reachable.value ? 'H2 online' : 'H2 offline'))
const h2StatusTone = computed(() => (h2Reachable.value ? 'success' : 'warning'))
const h2StatusMessage = computed(() => props.h2Status?.message ?? 'No H2 status yet')
const h2Firmware = computed(() => props.h2Status?.firmware ?? {})
const h2Ota = computed(() => props.h2Status?.ota ?? {})
const h2EndpointConfig = computed(() => props.h2Status?.endpointConfig ?? {})
const h2Zigbee = computed(() => props.h2Status?.zigbee ?? {})
const h2UptimeLabel = computed(() => formatDuration(props.h2Status?.uptimeMs))
const h2OtaLabel = computed(() => {
  if (!h2Ota.value.active) {
    return 'idle'
  }

  return `${h2Ota.value.written ?? 0} / ${h2Ota.value.expectedSize ?? 0} bytes`
})
const canRestartH2 = computed(() => h2Reachable.value && !h2Ota.value.active && !props.h2Restarting)
const usbDeviceList = computed(() => (Array.isArray(props.usbDevices?.devices) ? props.usbDevices.devices : []))
const usbDeviceCount = computed(() => props.usbDevices?.numDevices ?? usbDeviceList.value.length)
const usbDeviceCountLabel = computed(() => `${usbDeviceCount.value} ${usbDeviceCount.value === 1 ? 'device' : 'devices'}`)
const usbClientCount = computed(() => props.usbDevices?.numClients ?? 0)
const usbClientCountLabel = computed(() => `${usbClientCount.value} ${usbClientCount.value === 1 ? 'client' : 'clients'}`)
const usbHostInstalled = computed(() => Boolean(props.usbDevices?.hostInstalled))
const usbHostTone = computed(() => (usbHostInstalled.value ? 'success' : 'warning'))
const usbHostLabel = computed(() => (usbHostInstalled.value ? 'USB host installed' : 'USB host off'))
const usbDevicesMessage = computed(() => props.usbDevices?.message ?? 'No USB devices detected')
const uartPinLabel = computed(() => {
  const uart = props.h2Link?.uart
  if (!uart) {
    return 'not reported'
  }

  return `TX GPIO${uart.txGpio} / RX GPIO${uart.rxGpio}`
})
const reportedH2UartBaud = computed(() => {
  const baud = props.h2Status?.uart?.activeBaud ?? props.h2Link?.uart?.activeBaud ?? props.h2Link?.uart?.baud
  return Number.isFinite(baud) && baud > 0 ? baud : 0
})
const uartBaudLabel = computed(() => (reportedH2UartBaud.value > 0 ? `${reportedH2UartBaud.value} baud` : 'not reported'))
const haConfigured = computed(() => Boolean(props.config?.config?.ha?.tokenConfigured))
const haStatus = computed(() => props.health?.ha ?? 'unknown')
const haStatusLabel = computed(() => (haStatus.value === 'connected' ? 'connected' : haConfigured.value ? 'configured' : 'not configured'))
const haStatusTone = computed(() => (haStatus.value === 'connected' ? 'success' : 'warning'))
const zigbeeStatus = computed(() => {
  if (h2Zigbee.value.joined) {
    return 'joined'
  }
  if (h2Reachable.value && h2Zigbee.value.routingEnabled) {
    return 'H2 online'
  }
  if (h2Reachable.value) {
    return 'H2 reachable'
  }
  return props.health?.zigbeeLink ?? 'unknown'
})
const zigbeeStatusTone = computed(() => (h2Reachable.value || h2Zigbee.value.joined ? 'success' : 'warning'))
const zigbeeRoleLabel = computed(() => h2Zigbee.value.role || 'unknown')
const zigbeeRuntimeLabel = computed(() => {
  if (!h2Reachable.value) {
    return 'H2 offline'
  }
  if (h2Zigbee.value.pairingActive) {
    return `pairing ${formatDuration(zigbeePairingRemainingSeconds.value * 1000)}`
  }
  if (h2Zigbee.value.pairingRequested) {
    return 'pairing queued'
  }
  if (h2Zigbee.value.restartRequired) {
    return 'restart required'
  }
  if (h2Zigbee.value.waitingForConfig) {
    return 'waiting for mapping'
  }
  if (h2Zigbee.value.started) {
    return h2Zigbee.value.joined ? 'joined' : 'ready to pair'
  }
  return 'not started'
})
const zigbeeRuntimeTone = computed(() => {
  if (h2Zigbee.value.joined) {
    return 'success'
  }
  if (
    h2Zigbee.value.pairingActive ||
    h2Zigbee.value.pairingRequested ||
    h2Zigbee.value.waitingForConfig ||
    h2Zigbee.value.restartRequired
  ) {
    return 'warning'
  }
  if (h2Zigbee.value.started) {
    return 'neutral'
  }
  return 'neutral'
})
const zigbeeRoutingLabel = computed(() => (h2Zigbee.value.routingEnabled ? 'routing enabled' : 'routing off'))
const zigbeeRoutingTone = computed(() => (h2Zigbee.value.routingEnabled ? 'success' : 'warning'))
const zigbeeActiveEndpointLabel = computed(() => {
  const endpoint = h2Zigbee.value.activeEndpoint
  return Number.isFinite(endpoint) && endpoint > 0 ? endpoint : '-'
})
const zigbeeCommandsReceivedLabel = computed(() => h2Zigbee.value.commandsReceived ?? 0)
const zigbeePairingWindowSeconds = computed(() => {
  const windowSeconds = Number(h2Zigbee.value.pairingWindowSeconds)
  return Number.isFinite(windowSeconds) && windowSeconds > 0 ? windowSeconds : 180
})
const zigbeePairingRemainingSeconds = computed(() => {
  const remainingSeconds = Number(h2Zigbee.value.pairingRemainingSeconds)
  return Number.isFinite(remainingSeconds) && remainingSeconds > 0 ? remainingSeconds : 0
})
const zigbeePairingWindowLabel = computed(() => formatDuration(zigbeePairingWindowSeconds.value * 1000))
const zigbeePairingRemainingLabel = computed(() => {
  if (h2Zigbee.value.pairingActive) {
    return `${formatDuration(zigbeePairingRemainingSeconds.value * 1000)} remaining`
  }
  if (h2Zigbee.value.pairingRequested) {
    return 'queued'
  }
  return 'closed'
})
const zigbeeFactoryNewLabel = computed(() => (h2Zigbee.value.factoryNew ? 'yes' : 'no'))
const zigbeeNetworkLabel = computed(() => {
  const panId = Number(h2Zigbee.value.panId)
  const channel = Number(h2Zigbee.value.channel)
  const shortAddress = Number(h2Zigbee.value.shortAddress)
  if (!Number.isFinite(panId) || panId <= 0 || !Number.isFinite(channel) || channel <= 0) {
    return '-'
  }

  return `PAN ${formatHex16(panId)} / ch ${channel} / ${formatHex16(shortAddress)}`
})
const zigbeeLastSignalLabel = computed(() => {
  const signalName = h2Zigbee.value.lastSignalName || 'none'
  const statusName = h2Zigbee.value.lastStatusName || 'none'
  return `${signalName} / ${statusName}`
})
const zigbeeLastEventLabel = computed(() => h2Zigbee.value.lastEvent || '-')
const h2ZigbeeScan = computed(() => h2Zigbee.value.scan ?? {})
const h2ZigbeeScanNetworks = computed(() =>
  Array.isArray(h2ZigbeeScan.value.networks) ? h2ZigbeeScan.value.networks : [],
)
const h2ZigbeeScanActive = computed(() => Boolean(h2ZigbeeScan.value.active))
const h2ZigbeeScanStatusLabel = computed(() => {
  if (h2ZigbeeScanActive.value) {
    return 'scan running'
  }

  return h2ZigbeeScan.value.statusName || 'not scanned'
})
const h2ZigbeeScanNetworksLabel = computed(() => {
  const count = h2ZigbeeScanNetworks.value.length
  return `${count} ${count === 1 ? 'network' : 'networks'}`
})
const h2ZigbeeScanEventLabel = computed(() => h2ZigbeeScan.value.lastEvent || '-')
const canStartZigbeePairing = computed(() =>
  h2Reachable.value &&
  h2Zigbee.value.started &&
  !h2Zigbee.value.joined &&
  !h2Zigbee.value.restartRequired &&
  !h2Zigbee.value.waitingForConfig &&
  !h2Zigbee.value.pairingRequested &&
  !h2Zigbee.value.pairingActive &&
  !props.zigbeePairing &&
  !h2Ota.value.active,
)
const canStartH2ZigbeeScan = computed(() =>
  h2Reachable.value &&
  h2Zigbee.value.started &&
  !h2Zigbee.value.restartRequired &&
  !h2Zigbee.value.waitingForConfig &&
  !h2Zigbee.value.pairingRequested &&
  !h2Zigbee.value.pairingActive &&
  !props.zigbeePairing &&
  !props.h2ZigbeeScanning &&
  !h2ZigbeeScanActive.value &&
  !h2Ota.value.active,
)
const zigbeeNetworkActionBusy = computed(() => Boolean(props.zigbeeNetworkAction))
const canDisconnectZigbeeNetwork = computed(() =>
  h2Reachable.value &&
  h2Zigbee.value.started &&
  h2Zigbee.value.joined &&
  !h2Zigbee.value.pairingRequested &&
  !h2Zigbee.value.pairingActive &&
  !props.zigbeePairing &&
  !props.h2ZigbeeScanning &&
  !zigbeeNetworkActionBusy.value &&
  !h2Ota.value.active,
)
const canReconnectZigbeeNetwork = computed(() =>
  h2Reachable.value &&
  h2Zigbee.value.started &&
  !h2Zigbee.value.restartRequired &&
  !h2Zigbee.value.waitingForConfig &&
  !h2Zigbee.value.pairingRequested &&
  !h2Zigbee.value.pairingActive &&
  !props.zigbeePairing &&
  !props.h2ZigbeeScanning &&
  !zigbeeNetworkActionBusy.value &&
  !h2Ota.value.active,
)
const zigbeeActionItems = computed(() => [
  {
    id: 'restart',
    label: 'Restart H2',
    detail: 'Rebuild Zigbee endpoints after mapping or endpoint-type changes.',
    icon: RotateCcw,
    variant: 'primary',
    visible: Boolean(h2Zigbee.value.restartRequired),
    disabled: !canRestartH2.value,
    loading: props.h2Restarting,
  },
  {
    id: 'pair',
    label: 'Pair Zigbee',
    detail: 'Open a pairing window when the device is not joined yet.',
    icon: Radio,
    variant: 'primary',
    visible: !h2Zigbee.value.joined,
    disabled: !canStartZigbeePairing.value,
    loading: props.zigbeePairing,
  },
  {
    id: 'rejoin',
    label: h2Zigbee.value.joined ? 'Reannounce' : 'Reconnect',
    detail: h2Zigbee.value.joined
      ? 'Ask H2 to announce itself on the current network. Coordinators may still keep cached descriptors.'
      : 'Try to reconnect or start a bounded pairing window.',
    icon: RefreshCcw,
    variant: h2Zigbee.value.joined ? 'secondary' : 'primary',
    visible: true,
    disabled: !canReconnectZigbeeNetwork.value,
    loading: props.zigbeeNetworkAction === 'rejoin',
  },
  {
    id: 'scan',
    label: 'Scan Networks',
    detail: 'Diagnostic scan for nearby Zigbee networks.',
    icon: Search,
    variant: 'secondary',
    visible: true,
    disabled: !canStartH2ZigbeeScan.value,
    loading: props.h2ZigbeeScanning || h2ZigbeeScanActive.value,
  },
  {
    id: 'leave',
    label: 'Disconnect',
    detail: 'Leave the current network. Pairing will be required again.',
    icon: Unplug,
    variant: 'secondary',
    visible: Boolean(h2Zigbee.value.joined),
    disabled: !canDisconnectZigbeeNetwork.value,
    loading: props.zigbeeNetworkAction === 'leave',
  },
])
const primaryZigbeeAction = computed(() => {
  if (h2Zigbee.value.restartRequired) {
    return zigbeeActionItems.value.find((item) => item.id === 'restart')
  }
  if (!h2Zigbee.value.joined) {
    return zigbeeActionItems.value.find((item) => item.id === 'pair')
  }
  return zigbeeActionItems.value.find((item) => item.id === 'rejoin')
})
const secondaryZigbeeActions = computed(() =>
  zigbeeActionItems.value.filter((item) => item.visible && item.id !== primaryZigbeeAction.value?.id),
)
const zigbeeActionTitle = computed(() => {
  if (h2Zigbee.value.restartRequired) {
    return 'Endpoint restart needed'
  }
  if (h2Zigbee.value.waitingForConfig) {
    return 'Add at least one mapping first'
  }
  if (h2Zigbee.value.pairingActive || h2Zigbee.value.pairingRequested) {
    return 'Pairing is in progress'
  }
  if (h2Zigbee.value.joined) {
    return 'Zigbee is joined'
  }
  if (h2Zigbee.value.started) {
    return 'Ready to pair'
  }
  if (h2Reachable.value) {
    return 'Zigbee stack is not started'
  }
  return 'H2 is offline'
})
const zigbeeActionDetail = computed(() => {
  if (primaryZigbeeAction.value?.disabled && h2Zigbee.value.lastEvent) {
    return h2Zigbee.value.lastEvent
  }
  return primaryZigbeeAction.value?.detail || h2StatusMessage.value
})

watch(
  () => currentTransportId.value,
  (transport) => {
    selectedTransport.value = transport
  },
  { immediate: true },
)

function saveTransport() {
  emit('save', selectedTransport.value)
}

function runZigbeeAction(action) {
  if (!action || action.disabled) {
    return
  }

  if (action.id === 'restart') {
    emit('restartH2')
  } else if (action.id === 'pair') {
    emit('startZigbeePairing')
  } else if (action.id === 'scan') {
    emit('startH2ZigbeeScan')
  } else if (action.id === 'leave') {
    emit('disconnectZigbeeNetwork')
  } else if (action.id === 'rejoin') {
    emit('reconnectZigbeeNetwork')
  }
}

function actionButtonVariant(action) {
  return action?.variant === 'primary' ? 'flat' : 'outlined'
}

function actionButtonColor(action) {
  return action?.variant === 'primary' ? 'primary' : undefined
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

  if (days > 0) {
    return `${days}d ${hours}h`
  }
  if (hours > 0) {
    return `${hours}h ${minutes}m`
  }
  if (minutes > 0) {
    return `${minutes}m ${seconds}s`
  }
  return `${seconds}s`
}

function formatHex16(value) {
  if (!Number.isFinite(value) || value < 0) {
    return '0x0000'
  }

  return `0x${Math.trunc(value).toString(16).padStart(4, '0')}`
}

function boolLabel(value) {
  return value ? 'yes' : 'no'
}

function usbDeviceTitle(device) {
  return device.product || device.manufacturer || `USB address ${device.address ?? '-'}`
}

function usbVidPid(device) {
  if (device.vid && device.pid) {
    return `${device.vid}:${device.pid}`
  }

  return device.openError || 'VID/PID unavailable'
}

function usbClassLabel(device) {
  if (device.deviceClass === undefined || device.deviceClass === null) {
    return 'Class unavailable'
  }

  return `Class ${device.deviceClass} / ${device.deviceSubClass ?? '-'} / ${device.deviceProtocol ?? '-'}`
}
</script>

<template>
  <div class="page-stack">
    <PageHeader title="H2 + Zigbee" subtitle="H2 transport, Zigbee pairing and radio state" />

    <v-row dense align="start">
      <v-col cols="12" md="6">
      <v-card class="panel-card" variant="flat">
        <v-card-item>
          <v-card-title>Home Assistant</v-card-title>
        </v-card-item>
        <v-card-text>
        <div class="mode-status-row">
          <v-chip size="small" :color="toneColor(haStatusTone)">{{ haStatusLabel }}</v-chip>
          <v-chip size="small" :color="toneColor(haConfigured ? 'success' : 'warning')">
            {{ haConfigured ? 'token configured' : 'token missing' }}
          </v-chip>
        </div>
        <div class="detail-grid">
          <div>
            <span>URL</span>
            <strong>{{ config?.config?.ha?.url || 'not configured' }}</strong>
          </div>
          <div>
            <span>Runtime</span>
            <strong>{{ haStatus }}</strong>
          </div>
          <div>
            <span>Mapped entities</span>
            <strong>{{ config?.config?.mappings?.length ?? 0 }}</strong>
          </div>
        </div>
        </v-card-text>
      </v-card>
      </v-col>

      <v-col cols="12" md="6">
      <v-card class="panel-card" variant="flat">
        <v-card-item>
          <v-card-title>Zigbee</v-card-title>
        </v-card-item>
        <v-card-text>
        <div class="mode-status-row">
          <v-chip size="small" :color="toneColor(zigbeeRuntimeTone)">{{ zigbeeRuntimeLabel }}</v-chip>
          <v-chip size="small" :color="toneColor(zigbeeRoutingTone)">{{ zigbeeRoutingLabel }}</v-chip>
          <v-chip size="small" :color="toneColor(zigbeeStatusTone)">{{ zigbeeStatus }}</v-chip>
        </div>

        <div class="action-panel">
          <div>
            <span class="section-label">Recommended action</span>
            <strong>{{ zigbeeActionTitle }}</strong>
            <p>{{ zigbeeActionDetail }}</p>
          </div>
          <v-btn
            v-if="primaryZigbeeAction"
            :variant="actionButtonVariant(primaryZigbeeAction)"
            :color="actionButtonColor(primaryZigbeeAction)"
            :disabled="primaryZigbeeAction.disabled"
            :loading="primaryZigbeeAction.loading"
            @click="runZigbeeAction(primaryZigbeeAction)"
          >
            <template #prepend>
              <component :is="primaryZigbeeAction.icon" :size="17" />
            </template>
            {{ primaryZigbeeAction.label }}
          </v-btn>
        </div>

        <div class="button-row secondary-action-row" aria-label="Secondary Zigbee actions">
          <v-btn
            v-for="action in secondaryZigbeeActions"
            :key="action.id"
            :variant="actionButtonVariant(action)"
            :color="actionButtonColor(action)"
            size="small"
            :disabled="action.disabled"
            :loading="action.loading"
            :title="action.detail"
            @click="runZigbeeAction(action)"
          >
            <template #prepend>
              <component :is="action.icon" :size="16" />
            </template>
            {{ action.label }}
          </v-btn>
        </div>

        <v-alert v-if="h2Zigbee.restartRequired" text="Endpoint stack was updated. Restart H2 to rebuild Zigbee endpoints before pairing." type="warning" />
        <v-alert v-if="h2RestartMessage" :text="h2RestartMessage" type="success" />
        <v-alert v-if="h2RestartError" title="H2 restart failed" :text="h2RestartError" type="error" role="alert" />
        <v-alert v-if="zigbeePairMessage" :text="zigbeePairMessage" type="success" />
        <v-alert v-if="zigbeePairError" title="Zigbee pairing failed" :text="zigbeePairError" type="error" role="alert" />
        <v-alert v-if="h2ZigbeeScanMessage" :text="h2ZigbeeScanMessage" type="success" />
        <v-alert v-if="h2ZigbeeScanError" title="Zigbee scan failed" :text="h2ZigbeeScanError" type="error" role="alert" />
        <v-alert v-if="zigbeeNetworkActionMessage" :text="zigbeeNetworkActionMessage" type="success" />
        <v-alert v-if="zigbeeNetworkActionError" title="Zigbee network action failed" :text="zigbeeNetworkActionError" type="error" role="alert" />
        <div class="detail-grid">
          <div>
            <span>Role</span>
            <strong>{{ zigbeeRoleLabel }}</strong>
          </div>
          <div>
            <span>Stack</span>
            <strong>{{ zigbeeRuntimeLabel }}</strong>
          </div>
          <div>
            <span>Synced to H2</span>
            <strong>{{ h2EndpointConfig.count ?? 0 }}</strong>
          </div>
          <div>
            <span>Active endpoint</span>
            <strong>{{ zigbeeActiveEndpointLabel }}</strong>
          </div>
          <div>
            <span>Commands</span>
            <strong>{{ zigbeeCommandsReceivedLabel }}</strong>
          </div>
          <div>
            <span>Pair window</span>
            <strong>{{ zigbeePairingWindowLabel }}</strong>
          </div>
          <div>
            <span>Pair state</span>
            <strong>{{ zigbeePairingRemainingLabel }}</strong>
          </div>
          <div>
            <span>Factory new</span>
            <strong>{{ zigbeeFactoryNewLabel }}</strong>
          </div>
          <div>
            <span>Network</span>
            <strong>{{ zigbeeNetworkLabel }}</strong>
          </div>
          <div>
            <span>Last signal</span>
            <strong>{{ zigbeeLastSignalLabel }}</strong>
          </div>
          <div>
            <span>Last event</span>
            <strong>{{ zigbeeLastEventLabel }}</strong>
          </div>
          <div>
            <span>H2 link</span>
            <strong>{{ zigbeeStatus }}</strong>
          </div>
          <div>
            <span>Scan</span>
            <strong>{{ h2ZigbeeScanStatusLabel }}</strong>
          </div>
          <div>
            <span>Scan networks</span>
            <strong>{{ h2ZigbeeScanNetworksLabel }}</strong>
          </div>
          <div>
            <span>Scan event</span>
            <strong>{{ h2ZigbeeScanEventLabel }}</strong>
          </div>
        </div>
        <div v-if="h2ZigbeeScanNetworks.length > 0" class="zigbee-scan-list" aria-label="Zigbee scan networks">
          <article
            v-for="network in h2ZigbeeScanNetworks"
            :key="`${network.extendedPanId || network.panIdHex}-${network.channel}`"
            class="zigbee-scan-row"
          >
            <div class="zigbee-scan-row__main">
              <div>
                <strong>{{ network.panIdHex || formatHex16(network.panId) }}</strong>
                <span>{{ network.extendedPanId || '-' }}</span>
              </div>
              <v-chip size="small" color="secondary">{{ `ch ${network.channel ?? '-'}` }}</v-chip>
            </div>
            <dl class="zigbee-scan-meta">
              <div>
                <dt>Permit</dt>
                <dd>{{ boolLabel(network.permitJoining) }}</dd>
              </div>
              <div>
                <dt>Router capacity</dt>
                <dd>{{ boolLabel(network.routerCapacity) }}</dd>
              </div>
              <div>
                <dt>End device capacity</dt>
                <dd>{{ boolLabel(network.endDeviceCapacity) }}</dd>
              </div>
            </dl>
          </article>
        </div>
        </v-card-text>
      </v-card>
      </v-col>

      <v-col cols="12" md="6">
      <v-card class="panel-card" variant="flat">
        <v-card-item>
          <v-card-title>H2 Transport</v-card-title>
          <v-card-subtitle>P4 to H2 runtime link</v-card-subtitle>
        </v-card-item>
        <v-card-text>
        <form class="h2-link-form" @submit.prevent="saveTransport">
          <v-btn-toggle v-model="selectedTransport" class="mode-options" mandatory divided aria-label="H2 connection transport">
            <v-btn
              v-for="transport in supportedTransports"
              :key="transport.id"
              class="mode-option"
              :value="transport.id"
            >
              <strong>{{ transport.label }}</strong>
              <span>{{ transport.description || transport.id }}</span>
            </v-btn>
          </v-btn-toggle>

          <div class="h2-detail-grid">
            <div>
              <span>Active</span>
              <strong>{{ activeLabel }}</strong>
            </div>
            <div>
              <span>Stored</span>
              <strong>{{ currentTransport.label }}</strong>
            </div>
            <div>
              <span>Selected</span>
              <strong>{{ selectedTransportDescriptor.label }}</strong>
            </div>
            <div>
              <span>P4 USB mode</span>
              <strong>{{ h2Link?.p4UsbMode ?? selectedTransportDescriptor.p4UsbMode }}</strong>
            </div>
            <div>
              <span>P4 UART pins</span>
              <strong>{{ uartPinLabel }}</strong>
            </div>
            <div>
              <span>P4 UART baud</span>
              <strong>{{ uartBaudLabel }}</strong>
            </div>
          </div>

          <div class="mode-status-row">
            <v-chip size="small" :color="toneColor(statusTone)">{{ statusLabel }}</v-chip>
            <v-chip size="small" color="secondary">{{ h2Link?.usbHostInstalled ? 'USB host installed' : 'USB host off' }}</v-chip>
            <v-chip size="small" :color="toneColor(flashSupported ? 'success' : 'warning')">
              {{ flashSupported ? 'flasher ready' : 'flasher pending' }}
            </v-chip>
          </div>

          <v-alert v-if="saveMessage" :text="saveMessage" type="success" />
          <v-alert v-if="restartMessage" :text="restartMessage" type="success" />
          <v-alert v-if="saveError" title="H2 connection save failed" :text="saveError" type="error" role="alert" />
          <v-alert v-if="restartError" title="P4 restart failed" :text="restartError" type="error" role="alert" />

          <div class="button-row">
            <v-btn type="submit" color="primary" variant="flat" :disabled="!isDirty || saving" :loading="saving">
              <template #prepend>
                <Save :size="18" />
              </template>
              Save
            </v-btn>

            <v-btn variant="outlined" :disabled="restarting" :loading="restarting" @click="$emit('restart')">
              <template #prepend>
                <RotateCcw :size="18" />
              </template>
              Restart P4
            </v-btn>
          </div>
        </form>
        </v-card-text>
      </v-card>
      </v-col>

      <v-col cols="12" md="6">
      <v-card class="panel-card" variant="flat">
        <v-card-item>
          <v-card-title>H2 Runtime Status</v-card-title>
          <v-card-subtitle>Live response from the H2 UART agent</v-card-subtitle>
          <template #append>
          <v-btn variant="outlined" size="small" :disabled="h2StatusLoading" :loading="h2StatusLoading" aria-label="Refresh H2 status" @click="$emit('refreshH2Status')">
            <template #prepend>
              <RefreshCw :size="16" :class="{ 'is-spinning': h2StatusLoading }" />
            </template>
            Refresh
          </v-btn>
          </template>
        </v-card-item>
        <v-card-text>

        <div class="mode-status-row">
          <v-chip size="small" :color="toneColor(h2StatusTone)">{{ h2StatusLabel }}</v-chip>
          <v-chip size="small" :color="toneColor(h2Ota.active ? 'warning' : 'neutral')">{{ h2OtaLabel }}</v-chip>
        </div>

        <v-alert v-if="h2StatusError" title="H2 status failed" :text="h2StatusError" type="error" role="alert" />

        <div v-else-if="h2StatusLoading && !h2Status" class="state-block state-block--loading">
          <v-progress-circular color="primary" indeterminate size="22" width="3" aria-hidden="true" />
          <div>
            <strong>Loading H2 status</strong>
            <p>Waiting for the H2 runtime response.</p>
          </div>
        </div>

        <div v-else-if="!h2Reachable" class="state-block state-block--empty">
          <div>
            <strong>{{ h2StatusMessage }}</strong>
            <p>{{ h2Link?.uart?.installed ? 'No runtime info frame received.' : 'P4 UART runtime is not active.' }}</p>
          </div>
        </div>

        <div v-else class="h2-detail-grid">
          <div>
            <span>Firmware</span>
            <strong>{{ h2Firmware.name || '-' }}</strong>
          </div>
          <div>
            <span>Version</span>
            <strong>{{ h2Firmware.version || '-' }}</strong>
          </div>
          <div>
            <span>Build</span>
            <strong>{{ h2Firmware.buildTimestamp || '-' }}</strong>
          </div>
          <div>
            <span>IDF</span>
            <strong>{{ h2Firmware.idf || '-' }}</strong>
          </div>
          <div>
            <span>Uptime</span>
            <strong>{{ h2UptimeLabel }}</strong>
          </div>
          <div>
            <span>OTA agent</span>
            <strong>{{ h2Ota.active ? 'writing' : 'ready' }}</strong>
          </div>
          <div>
            <span>Endpoint config</span>
            <strong>{{ h2EndpointConfig.count ?? 0 }} / rev {{ h2EndpointConfig.revision ?? 0 }}</strong>
          </div>
          <div>
            <span>UART baud</span>
            <strong>{{ uartBaudLabel }}</strong>
          </div>
        </div>
        </v-card-text>
      </v-card>
      </v-col>

      <v-col v-if="debugMode" cols="12" md="6">
      <v-card class="panel-card" variant="flat">
        <v-card-item>
          <v-card-title>P4 USB Devices</v-card-title>
          <v-card-subtitle>Devices enumerated by the P4 USB host</v-card-subtitle>
          <template #append>
          <v-btn variant="outlined" size="small" :disabled="usbDevicesLoading" :loading="usbDevicesLoading" aria-label="Refresh USB devices" @click="$emit('refreshUsbDevices')">
            <template #prepend>
              <RefreshCw :size="16" :class="{ 'is-spinning': usbDevicesLoading }" />
            </template>
            Refresh
          </v-btn>
          </template>
        </v-card-item>
        <v-card-text>

        <div class="mode-status-row">
          <v-chip size="small" :color="toneColor(usbHostTone)">{{ usbHostLabel }}</v-chip>
          <v-chip size="small" color="secondary">{{ usbDeviceCountLabel }}</v-chip>
          <v-chip size="small" color="secondary">{{ usbClientCountLabel }}</v-chip>
        </div>

        <v-alert v-if="usbDevicesError" title="USB device scan failed" :text="usbDevicesError" type="error" role="alert" />

        <div v-else-if="usbDevicesLoading && !usbDevices" class="state-block state-block--loading">
          <v-progress-circular color="primary" indeterminate size="22" width="3" aria-hidden="true" />
          <div>
            <strong>Loading USB devices</strong>
            <p>Waiting for the P4 USB host state.</p>
          </div>
        </div>

        <div v-else-if="!usbHostInstalled" class="state-block state-block--empty">
          <div>
            <strong>USB host is not active</strong>
            <p>{{ usbDevicesMessage }}</p>
          </div>
        </div>

        <div v-else-if="usbDeviceList.length === 0" class="state-block state-block--empty">
          <div>
            <strong>No USB devices detected</strong>
            <p>Check H2 power, D+/D- wiring, and the P4 USB OTG header.</p>
          </div>
        </div>

        <div v-else class="usb-device-list">
          <article v-for="device in usbDeviceList" :key="device.address" class="usb-device-row">
            <div class="usb-device-row__main">
              <div>
                <strong>{{ usbDeviceTitle(device) }}</strong>
                <span>{{ usbVidPid(device) }}</span>
              </div>
              <v-chip size="small" color="secondary">{{ device.speed || 'unknown' }}</v-chip>
            </div>

            <dl class="usb-device-meta">
              <div>
                <dt>Address</dt>
                <dd>{{ device.address ?? '-' }}</dd>
              </div>
              <div>
                <dt>Interfaces</dt>
                <dd>{{ device.numInterfaces ?? '-' }}</dd>
              </div>
              <div>
                <dt>Class</dt>
                <dd>{{ usbClassLabel(device) }}</dd>
              </div>
              <div>
                <dt>Serial</dt>
                <dd>{{ device.serialNumber || '-' }}</dd>
              </div>
            </dl>

            <p v-if="device.openError" class="usb-device-error">{{ device.openError }}</p>
          </article>
        </div>
        </v-card-text>
      </v-card>
      </v-col>

      <v-col v-if="debugMode" cols="12" md="6">
      <v-card class="panel-card" variant="flat">
        <v-card-item>
          <v-card-title>Raw H2 Link State</v-card-title>
        </v-card-item>
        <v-card-text>
          <JsonBlock :value="h2Link" empty-text="No H2 link data" />
        </v-card-text>
      </v-card>
      </v-col>

      <v-col v-if="debugMode" cols="12" md="6">
      <v-card class="panel-card" variant="flat">
        <v-card-item>
          <v-card-title>Raw H2 Runtime State</v-card-title>
        </v-card-item>
        <v-card-text>
          <JsonBlock :value="h2Status" empty-text="No H2 runtime data" />
        </v-card-text>
      </v-card>
      </v-col>
    </v-row>
  </div>
</template>

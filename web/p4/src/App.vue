<script setup>
import { computed, defineAsyncComponent, onBeforeUnmount, onMounted, ref, watch } from 'vue'
import { useI18n } from 'vue-i18n'
import AppSnackbar from './components/AppSnackbar.vue'
import UnsavedChangesDialog from './components/UnsavedChangesDialog.vue'
import AppLayout from './layouts/AppLayout.vue'
import { uiModeRank, usePreferences } from './composables/usePreferences'
import { useSnackbar } from './composables/useSnackbar'
import { useUnsavedChangesGuard } from './composables/useUnsavedChanges'
import { createNavigationItems, findNavigationItem, flattenNavigationItems } from './navigation'
import FirmwareUpdateNotice from './components/FirmwareUpdateNotice.vue'

const DeviceStatePage = defineAsyncComponent(() => import('./pages/DeviceStatePage.vue'))
const DiagnosticsPage = defineAsyncComponent(() => import('./pages/DiagnosticsPage.vue'))
const FirmwarePage = defineAsyncComponent(() => import('./pages/FirmwarePage.vue'))
const H2ConnectionPage = defineAsyncComponent(() => import('./pages/H2ConnectionPage.vue'))
const MappingsPage = defineAsyncComponent(() => import('./pages/MappingsPage.vue'))
const MqttPage = defineAsyncComponent(() => import('./pages/MqttPage.vue'))
const NetworkPage = defineAsyncComponent(() => import('./pages/NetworkPage.vue'))
const OverviewPage = defineAsyncComponent(() => import('./pages/OverviewPage.vue'))
const SetupPage = defineAsyncComponent(() => import('./pages/SetupPage.vue'))

const {
  theme,
  uiMode,
  refreshIntervalMs,
} = usePreferences()
const { t } = useI18n({ useScope: 'global' })
const { showSnackbar, closeSnackbar } = useSnackbar()
const { hasUnsavedChanges, dirtyLabels, discardAllChanges } = useUnsavedChangesGuard()

const haEntityDomains = ['switch', 'light', 'sensor', 'binary_sensor']

const health = ref(null)
const config = ref(null)
const ota = ref(null)
const onlineUpdate = ref(null)
const onlineUpdateLoading = ref(false)
const onlineUpdateSaving = ref(false)
const onlineUpdateActionError = ref('')
const h2Link = ref(null)
const h2Status = ref(null)
const deviceStates = ref(null)
const networkConfig = ref(null)
const networkStatus = ref(null)
const mqtt = ref(null)
const usbDevices = ref(null)
const p4Logs = ref(null)
const error = ref('')
const firmwareFile = ref(null)
const uploadError = ref('')
const uploadMessage = ref('')
const uploadProgress = ref(0)
const uploading = ref(false)
const configSaving = ref(false)
const configSaveError = ref('')
const configSaveMessage = ref('')
const configBackupLoading = ref(false)
const configBackupError = ref('')
const configBackupMessage = ref('')
const configRestoring = ref(false)
const configRestoreError = ref('')
const configRestoreMessage = ref('')
const mappingsSaving = ref(false)
const mappingsSaveError = ref('')
const mappingsSaveMessage = ref('')
const haConnectTesting = ref(false)
const haConnectError = ref('')
const haConnectResult = ref(null)
const haEntities = ref({})
const haEntitiesLoading = ref(false)
const haEntitiesError = ref('')
const h2LinkError = ref('')
const h2LinkMessage = ref('')
const h2LinkSaving = ref(false)
const h2StatusError = ref('')
const h2StatusLoading = ref(false)
const deviceStatesError = ref('')
const deviceStatesLoading = ref(false)
const deviceCommandError = ref('')
const deviceCommandMessage = ref('')
const deviceCommandPending = ref({})
const zigbeePairing = ref(false)
const zigbeePairError = ref('')
const zigbeePairMessage = ref('')
const h2ZigbeeScanning = ref(false)
const h2ZigbeeScanError = ref('')
const h2ZigbeeScanMessage = ref('')
const zigbeeNetworkAction = ref('')
const zigbeeNetworkActionError = ref('')
const zigbeeNetworkActionMessage = ref('')
const h2FirmwareFile = ref(null)
const h2UploadError = ref('')
const h2UploadMessage = ref('')
const h2UploadProgress = ref(0)
const h2UploadStats = ref({
  loadedBytes: 0,
  totalBytes: 0,
  startedAt: 0,
  updatedAt: 0,
  finishedAt: 0,
})
const h2Uploading = ref(false)
const p4RestartError = ref('')
const p4RestartMessage = ref('')
const p4Restarting = ref(false)
const h2RestartError = ref('')
const h2RestartMessage = ref('')
const h2Restarting = ref(false)
const usbDevicesError = ref('')
const usbDevicesLoading = ref(false)
const p4LogsError = ref('')
const p4LogsLoading = ref(false)
const p4LogsStreaming = ref(false)
const networkConfigError = ref('')
const networkConfigLoading = ref(false)
const networkConfigSaving = ref(false)
const networkConfigSaveError = ref('')
const networkConfigSaveMessage = ref('')
const networkStatusError = ref('')
const networkStatusLoading = ref(false)
const mqttLoading = ref(false)
const mqttSaving = ref(false)
const mqttLoadError = ref('')
const mqttSaveError = ref('')
const mqttSaveMessage = ref('')
const loading = ref(false)
const authReady = ref(false)
const authLoading = ref(false)
const authStatus = ref(null)
const authPassword = ref('')
const authPasswordConfirm = ref('')
const authError = ref('')
const csrfToken = ref('')
const activePage = ref('overview')
const unsavedChangesDialogOpen = ref(false)
const initialFirmwareVersion = ref('')
const detectedFirmwareVersion = ref('')
let zigbeePairingStatusTimer = 0
let h2ZigbeeScanStatusTimer = 0
let automaticRefreshTimer = 0
let onlineUpdatePollTimer = 0
let automaticRefreshInFlight = false
let p4LogsEventSource = null
let h2StatusRequestInFlight = false
let usbDevicesRequestInFlight = false
let p4LogsRequestInFlight = false
let deviceStatesRequestInFlight = false
let protectedAction = null

const navigationSetupRequired = computed(() => config.value?.setupRequired !== false)
const visibleNavigationItems = computed(() => filterNavigationItems(
  createNavigationItems({ setupRequired: navigationSetupRequired.value }),
  uiMode.value,
))
const currentPage = computed(() => findNavigationItem(activePage.value, visibleNavigationItems.value))
const authConfigured = computed(() => Boolean(authStatus.value?.configured))
const authAuthenticated = computed(() => Boolean(authStatus.value?.authenticated))
const authPasswordMinLength = computed(() => Number(authStatus.value?.passwordMinLength ?? 8))
const firmwareUpdateAvailable = computed(
  () => Boolean(initialFirmwareVersion.value && detectedFirmwareVersion.value && initialFirmwareVersion.value !== detectedFirmwareVersion.value),
)

watch([
  uploadMessage,
  configSaveMessage,
  configBackupMessage,
  configRestoreMessage,
  mappingsSaveMessage,
  h2LinkMessage,
  deviceCommandMessage,
  zigbeePairMessage,
  h2ZigbeeScanMessage,
  zigbeeNetworkActionMessage,
  h2UploadMessage,
  p4RestartMessage,
  h2RestartMessage,
  networkConfigSaveMessage,
  mqttSaveMessage,
], (messages, previousMessages = []) => {
  messages.forEach((message, index) => {
    if (message && message !== previousMessages[index]) {
      showSnackbar(message)
    }
  })
})

function modeAllows(currentMode, requiredMode = 'standard') {
  return uiModeRank[currentMode] >= uiModeRank[requiredMode]
}

function filterNavigationItems(items, currentMode) {
  return items.flatMap((item) => {
    if (!modeAllows(currentMode, item.minMode)) {
      return []
    }

    const children = item.children ? filterNavigationItems(item.children, currentMode) : undefined
    if (!item.route && children?.length === 0) {
      return []
    }

    return [{ ...item, children }]
  })
}

function applyAuthStatus(payload) {
  authStatus.value = payload
  csrfToken.value = payload?.csrfToken || ''
}

function clearAuthenticatedRuntime(message = '') {
  stopZigbeePairingStatusPolling()
  stopH2ZigbeeScanStatusPolling()
  stopAutomaticRefresh()
  stopOnlineUpdatePoll()
  stopP4LogsStream()
  closeSnackbar()
  csrfToken.value = ''
  authStatus.value = {
    ...(authStatus.value ?? {}),
    configured: authStatus.value?.configured ?? true,
    authenticated: false,
  }
  if (message) {
    authError.value = message
  }
}

async function apiFetch(url, options = {}) {
  const method = String(options.method || 'GET').toUpperCase()
  const headers = new Headers(options.headers || {})
  if (!['GET', 'HEAD', 'OPTIONS'].includes(method) && csrfToken.value) {
    headers.set('X-CSRF-Token', csrfToken.value)
  }

  const response = await fetch(url, {
    ...options,
    headers,
    credentials: 'same-origin',
  })
  if (response.status === 401) {
    clearAuthenticatedRuntime(t('auth.sessionExpired'))
  }
  return response
}

async function readJson(response, label) {
  if (!response.ok) {
    let detail = ''
    try {
      detail = await response.text()
    } catch {
      detail = ''
    }
    throw new Error(`${label} failed (${response.status})${detail ? `: ${detail}` : ''}`)
  }

  return response.json()
}

async function loadAuthStatus() {
  authLoading.value = true
  authError.value = ''

  try {
    const response = await fetch('/api/auth/status', { cache: 'no-store', credentials: 'same-origin' })
    applyAuthStatus(await readJson(response, 'Authentication status'))
  } catch (err) {
    authError.value = err instanceof Error ? err.message : String(err)
  } finally {
    authLoading.value = false
    authReady.value = true
  }
}

async function initializeApp() {
  await loadAuthStatus()
  if (authAuthenticated.value) {
    await load()
  }
}

async function submitAuth() {
  if (authLoading.value) {
    return
  }

  authError.value = ''
  if (!authConfigured.value && authPassword.value !== authPasswordConfirm.value) {
    authError.value = t('auth.passwordsDoNotMatch')
    return
  }
  if (authPassword.value.length < authPasswordMinLength.value) {
    authError.value = t('auth.passwordMinimum', { count: authPasswordMinLength.value })
    return
  }

  authLoading.value = true
  try {
    const response = await fetch(authConfigured.value ? '/api/auth/login' : '/api/auth/setup', {
      method: 'POST',
      credentials: 'same-origin',
      headers: {
        'Content-Type': 'application/json',
      },
      body: JSON.stringify({ password: authPassword.value }),
    })
    applyAuthStatus(await readJson(response, authConfigured.value ? 'Login' : 'Admin setup'))
    authPassword.value = ''
    authPasswordConfirm.value = ''
    await load()
  } catch (err) {
    authError.value = err instanceof Error ? err.message : String(err)
  } finally {
    authLoading.value = false
  }
}

async function logout() {
  try {
    await apiFetch('/api/auth/logout', { method: 'POST' })
  } catch {
    // The local state is cleared even if the device is already gone/restarting.
  }
  clearAuthenticatedRuntime()
  authPassword.value = ''
  authPasswordConfirm.value = ''
}

function emptyHaEntityGroups() {
  return Object.fromEntries(haEntityDomains.map((domain) => [domain, []]))
}

function groupHaEntitiesByDomain(entities) {
  const groups = emptyHaEntityGroups()
  for (const entity of Array.isArray(entities) ? entities : []) {
    const domain = entity?.domain || String(entity?.entityId || '').split('.')[0]
    if (Object.prototype.hasOwnProperty.call(groups, domain)) {
      groups[domain].push(entity)
    }
  }
  return groups
}

function mappingsSaveResultMessage(payload) {
  const sync = payload?.h2Sync
  if (!sync) {
    return payload?.validation?.message || 'Mappings saved.'
  }

  if (sync.ok) {
    if (sync.restartScheduled) {
      return sync.restartMessage
        ? `Mappings saved and synced to H2. H2 is restarting: ${sync.restartMessage}`
        : 'Mappings saved and synced to H2. H2 is restarting to rebuild Zigbee endpoints.'
    }
    if (sync.restartRequired) {
      return sync.restartMessage
        ? `Mappings saved and synced to H2. Restart H2 manually: ${sync.restartMessage}`
        : 'Mappings saved and synced to H2. Restart H2 to rebuild Zigbee endpoints.'
    }
    return sync.message ? `Mappings saved and synced to H2. ${sync.message}` : 'Mappings saved and synced to H2.'
  }

  if (sync.skipped) {
    return sync.message ? `Mappings saved. H2 sync skipped: ${sync.message}` : 'Mappings saved. H2 sync skipped.'
  }

  return sync.message ? `Mappings saved. H2 sync failed: ${sync.message}` : 'Mappings saved. H2 sync failed.'
}

function firmwareVersionFrom(payload) {
  return payload?.version || payload?.app?.version || ''
}

function rememberFirmwareVersion(payload) {
  const version = firmwareVersionFrom(payload)
  if (!version) {
    return
  }

  if (!initialFirmwareVersion.value) {
    initialFirmwareVersion.value = version
    return
  }

  if (version !== initialFirmwareVersion.value) {
    detectedFirmwareVersion.value = version
  }
}

async function load() {
  error.value = ''
  loading.value = true

  try {
    const [healthResponse, configResponse, otaResponse, h2LinkResponse] = await Promise.all([
      apiFetch('/api/health', { cache: 'no-store' }),
      apiFetch('/api/config', { cache: 'no-store' }),
      apiFetch('/api/ota/status', { cache: 'no-store' }),
      apiFetch('/api/h2/link-config', { cache: 'no-store' }),
    ])

    const nextHealth = await readJson(healthResponse, 'Health')
    health.value = nextHealth
    config.value = await readJson(configResponse, 'Configuration')
    ota.value = await readJson(otaResponse, 'OTA status')
    h2Link.value = await readJson(h2LinkResponse, 'H2 link')
    rememberFirmwareVersion(nextHealth)
    const followUpRequests = [fetchUsbDevices(), fetchH2Status(), fetchNetwork(), fetchMqtt(), refreshOnlineUpdate()]
    if (activePage.value === 'devices') {
      followUpRequests.push(fetchDeviceStates())
    }
    if (activePage.value === 'diagnostics') {
      followUpRequests.push(fetchP4Logs())
    }
    await Promise.all(followUpRequests)
  } catch (err) {
    error.value = err instanceof Error ? err.message : String(err)
  } finally {
    loading.value = false
  }
}

async function fetchH2Status({ silent = false } = {}) {
  if (h2StatusRequestInFlight) {
    return
  }

  h2StatusRequestInFlight = true
  h2StatusError.value = ''
  if (!silent) {
    h2StatusLoading.value = true
  }

  try {
    const response = await apiFetch('/api/h2/status', { cache: 'no-store' })
    h2Status.value = await readJson(response, 'H2 status')
  } catch (err) {
    h2StatusError.value = err instanceof Error ? err.message : String(err)
  } finally {
    h2StatusRequestInFlight = false
    if (!silent) {
      h2StatusLoading.value = false
    }
  }
}

function h2ZigbeePairingInProgress() {
  const zigbee = h2Status.value?.zigbee
  return Boolean(zigbee?.pairingRequested || zigbee?.pairingActive)
}

function shouldPollZigbeePairingStatus() {
  return Boolean(zigbeePairing.value || h2ZigbeePairingInProgress())
}

function zigbeePairingInactiveMessage() {
  const zigbee = h2Status.value?.zigbee
  if (!zigbee) {
    return 'Pairing did not start.'
  }
  if (zigbee.restartRequired) {
    return 'Restart H2 to rebuild Zigbee endpoints before pairing.'
  }
  if (zigbee.waitingForConfig) {
    return 'H2 is waiting for endpoint config before pairing.'
  }
  if (!zigbee.started) {
    return 'Zigbee stack is not started.'
  }
  if (zigbee.lastEvent && zigbee.lastEvent !== 'no Zigbee signal yet') {
    return zigbee.lastEvent
  }
  return 'Pairing is not active.'
}

function reconcileZigbeePairingStatus() {
  const zigbee = h2Status.value?.zigbee
  if (!zigbeePairMessage.value || !zigbee) {
    return
  }
  if (zigbee.pairingRequested || zigbee.pairingActive) {
    return
  }
  if (zigbee.joined) {
    zigbeePairMessage.value = 'Zigbee joined.'
    zigbeePairError.value = ''
    return
  }

  zigbeePairMessage.value = ''
  zigbeePairError.value = zigbeePairingInactiveMessage()
}

function stopZigbeePairingStatusPolling() {
  if (zigbeePairingStatusTimer) {
    window.clearInterval(zigbeePairingStatusTimer)
    zigbeePairingStatusTimer = 0
  }
}

function startZigbeePairingStatusPolling() {
  if (zigbeePairingStatusTimer) {
    return
  }

  zigbeePairingStatusTimer = window.setInterval(async () => {
    if (h2StatusLoading.value) {
      return
    }

    await fetchH2Status()
    if (!shouldPollZigbeePairingStatus()) {
      reconcileZigbeePairingStatus()
      stopZigbeePairingStatusPolling()
    }
  }, 5000)
}

async function startZigbeePairing() {
  if (zigbeePairing.value) {
    return
  }

  zigbeePairError.value = ''
  zigbeePairMessage.value = ''
  zigbeePairing.value = true

  try {
    const response = await apiFetch('/api/zigbee?action=pair', { method: 'POST' })
    const result = await readJson(response, 'Zigbee pairing')
    zigbeePairMessage.value = result?.message || 'Pairing started.'
    await fetchH2Status()
    if (h2ZigbeePairingInProgress()) {
      startZigbeePairingStatusPolling()
    } else {
      reconcileZigbeePairingStatus()
    }
  } catch (err) {
    zigbeePairError.value = err instanceof Error ? err.message : String(err)
  } finally {
    zigbeePairing.value = false
  }
}

function h2ZigbeeScanInProgress() {
  return Boolean(h2Status.value?.zigbee?.scan?.active)
}

function h2ZigbeeScanFinishedMessage() {
  const scan = h2Status.value?.zigbee?.scan
  if (!scan) {
    return 'Zigbee scan status is unavailable.'
  }

  const networks = Array.isArray(scan.networks) ? scan.networks : []
  if (networks.length > 0) {
    return `Zigbee scan completed: ${networks.length} ${networks.length === 1 ? 'network' : 'networks'} found.`
  }
  if (scan.lastEvent && scan.lastEvent !== 'no scan yet') {
    return scan.lastEvent
  }
  return 'Zigbee scan completed: no networks found.'
}

function stopH2ZigbeeScanStatusPolling() {
  if (h2ZigbeeScanStatusTimer) {
    window.clearInterval(h2ZigbeeScanStatusTimer)
    h2ZigbeeScanStatusTimer = 0
  }
}

function startH2ZigbeeScanStatusPolling() {
  if (h2ZigbeeScanStatusTimer) {
    return
  }

  h2ZigbeeScanStatusTimer = window.setInterval(async () => {
    if (h2StatusLoading.value) {
      return
    }

    await fetchH2Status()
    if (!h2ZigbeeScanInProgress()) {
      if (!h2StatusError.value) {
        h2ZigbeeScanMessage.value = h2ZigbeeScanFinishedMessage()
      }
      stopH2ZigbeeScanStatusPolling()
    }
  }, 2500)
}

async function startH2ZigbeeScan() {
  if (h2ZigbeeScanning.value) {
    return
  }

  h2ZigbeeScanError.value = ''
  h2ZigbeeScanMessage.value = ''
  h2ZigbeeScanning.value = true

  try {
    const response = await apiFetch('/api/zigbee?action=scan', { method: 'POST' })
    const result = await readJson(response, 'Zigbee scan')
    h2ZigbeeScanMessage.value = result?.message || 'Zigbee scan started.'
    await fetchH2Status()
    if (h2ZigbeeScanInProgress()) {
      startH2ZigbeeScanStatusPolling()
    } else {
      h2ZigbeeScanMessage.value = h2ZigbeeScanFinishedMessage()
    }
  } catch (err) {
    h2ZigbeeScanError.value = err instanceof Error ? err.message : String(err)
  } finally {
    h2ZigbeeScanning.value = false
  }
}

async function runZigbeeNetworkAction(action, label) {
  if (zigbeeNetworkAction.value) {
    return
  }

  zigbeeNetworkActionError.value = ''
  zigbeeNetworkActionMessage.value = ''
  zigbeeNetworkAction.value = action

  try {
    const response = await apiFetch(`/api/zigbee?action=${encodeURIComponent(action)}`, { method: 'POST' })
    const result = await readJson(response, label)
    zigbeeNetworkActionMessage.value = result?.message || `${label} accepted.`
    await fetchH2Status()
    if (action === 'rejoin' && h2ZigbeePairingInProgress()) {
      startZigbeePairingStatusPolling()
    }
  } catch (err) {
    zigbeeNetworkActionError.value = err instanceof Error ? err.message : String(err)
  } finally {
    zigbeeNetworkAction.value = ''
  }
}

async function disconnectZigbeeNetwork() {
  stopZigbeePairingStatusPolling()
  await runZigbeeNetworkAction('leave', 'Zigbee disconnect')
}

async function reconnectZigbeeNetwork() {
  await runZigbeeNetworkAction('rejoin', 'Zigbee reconnect')
}

async function fetchUsbDevices({ silent = false } = {}) {
  if (usbDevicesRequestInFlight) {
    return
  }

  usbDevicesRequestInFlight = true
  usbDevicesError.value = ''
  if (!silent) {
    usbDevicesLoading.value = true
  }

  try {
    const response = await apiFetch('/api/p4/usb/devices', { cache: 'no-store' })
    usbDevices.value = await readJson(response, 'USB devices')
  } catch (err) {
    usbDevicesError.value = err instanceof Error ? err.message : String(err)
  } finally {
    usbDevicesRequestInFlight = false
    if (!silent) {
      usbDevicesLoading.value = false
    }
  }
}

async function fetchP4Logs({ silent = false } = {}) {
  if (p4LogsRequestInFlight) {
    return
  }

  p4LogsRequestInFlight = true
  p4LogsError.value = ''
  if (!silent) {
    p4LogsLoading.value = true
  }

  try {
    const response = await apiFetch('/api/p4/logs?limit=160', { cache: 'no-store' })
    p4Logs.value = await readJson(response, 'P4 logs')
  } catch (err) {
    p4LogsError.value = err instanceof Error ? err.message : String(err)
  } finally {
    p4LogsRequestInFlight = false
    if (!silent) {
      p4LogsLoading.value = false
    }
  }
}

function appendP4LogEntry(entry) {
  if (!entry || typeof entry.sequence !== 'number') {
    return
  }

  const current = p4Logs.value ?? { ok: true, capacity: 192, entries: [] }
  const capacity = current.capacity || 192
  const entries = [...(Array.isArray(current.entries) ? current.entries : []), entry]
    .filter((item, index, list) => list.findIndex((candidate) => candidate.sequence === item.sequence) === index)
    .sort((a, b) => a.sequence - b.sequence)
    .slice(-capacity)

  p4Logs.value = {
    ...current,
    ok: true,
    count: entries.length,
    firstSequence: entries[0]?.sequence ?? 0,
    lastSequence: Math.max(current.lastSequence ?? 0, entry.sequence),
    entries,
  }
}

function handleP4LogEvent(event) {
  try {
    appendP4LogEntry(JSON.parse(event.data))
  } catch (err) {
    p4LogsError.value = err instanceof Error ? err.message : String(err)
  }
}

function handleP4LogHello(event) {
  p4LogsStreaming.value = true
  try {
    const payload = JSON.parse(event.data)
    const current = p4Logs.value ?? { ok: true, capacity: 192, entries: [] }
    p4Logs.value = {
      ...current,
      ok: true,
      sinkEnabled: payload.sinkEnabled,
      sinkInstalled: payload.sinkInstalled,
      lastSequence: Math.max(current.lastSequence ?? 0, payload.lastSequence ?? 0),
    }
  } catch {
    // Older firmware sent a minimal hello event; streaming state is enough.
  }
}

function handleP4LogOverflow() {
  fetchP4Logs()
}

function applyNetworkPayload(payload) {
  if (payload?.status) {
    networkStatus.value = payload.status
  }
  if (payload?.config) {
    networkConfig.value = payload.config
  }
}

async function fetchNetwork() {
  networkStatusError.value = ''
  networkConfigError.value = ''
  networkStatusLoading.value = true
  networkConfigLoading.value = true

  try {
    const response = await apiFetch('/api/network', { cache: 'no-store' })
    applyNetworkPayload(await readJson(response, 'Network'))
  } catch (err) {
    const message = err instanceof Error ? err.message : String(err)
    networkStatusError.value = message
    networkConfigError.value = message
  } finally {
    networkStatusLoading.value = false
    networkConfigLoading.value = false
  }
}

async function saveNetworkConfig(payload) {
  if (networkConfigSaving.value) {
    return
  }

  networkConfigSaveError.value = ''
  networkConfigSaveMessage.value = ''
  networkConfigSaving.value = true

  try {
    const response = await apiFetch('/api/network', {
      method: 'PUT',
      headers: {
        'Content-Type': 'application/json',
      },
      body: JSON.stringify(payload),
    })
    applyNetworkPayload(await readJson(response, 'Network configuration save'))
    networkConfigSaveMessage.value = networkConfig.value?.restartRequired
      ? 'Network settings saved. Restart required.'
      : 'Network settings saved.'
  } catch (err) {
    networkConfigSaveError.value = err instanceof Error ? err.message : String(err)
  } finally {
    networkConfigSaving.value = false
  }
}

async function refreshNetwork() {
  await fetchNetwork()
}

async function fetchMqtt({ silent = false } = {}) {
  mqttLoadError.value = ''
  if (!silent) mqttLoading.value = true

  try {
    const response = await apiFetch('/api/mqtt', { cache: 'no-store' })
    mqtt.value = await readJson(response, 'MQTT')
  } catch (err) {
    mqttLoadError.value = err instanceof Error ? err.message : String(err)
  } finally {
    mqttLoading.value = false
  }
}

async function saveMqtt(payload) {
  if (mqttSaving.value) return

  mqttSaveError.value = ''
  mqttSaveMessage.value = ''
  mqttSaving.value = true
  try {
    const response = await apiFetch('/api/mqtt', {
      method: 'PUT',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify(payload),
    })
    mqtt.value = await readJson(response, 'MQTT configuration save')
    mqttSaveMessage.value = payload.enabled
      ? t('mqtt.messages.savedAndConnecting')
      : t('mqtt.messages.savedDisabled')
  } catch (err) {
    mqttSaveError.value = err instanceof Error ? err.message : String(err)
  } finally {
    mqttSaving.value = false
  }
}

async function checkFirmwareVersion() {
  if (!authAuthenticated.value) {
    return
  }

  try {
    const response = await apiFetch('/api/health', { cache: 'no-store' })
    const nextHealth = await readJson(response, 'Health')
    health.value = nextHealth
    rememberFirmwareVersion(nextHealth)
  } catch {
    // The device may be rebooting after OTA. Keep the current UI until it responds again.
  }
}

function fileFromInputPayload(payload) {
  if (typeof File !== 'undefined' && payload instanceof File) {
    return payload
  }
  if (Array.isArray(payload)) {
    return payload[0] ?? null
  }
  return payload?.target?.files?.[0] ?? null
}

function onFirmwareFileChange(event) {
  firmwareFile.value = fileFromInputPayload(event)
  uploadError.value = ''
  uploadMessage.value = ''
  uploadProgress.value = 0
}

async function uploadFirmware() {
  if (!firmwareFile.value || uploading.value) {
    return
  }

  uploadError.value = ''
  uploadMessage.value = ''
  uploadProgress.value = 0
  uploading.value = true

  await new Promise((resolve) => {
    const xhr = new XMLHttpRequest()
    xhr.open('POST', '/api/ota/p4', true)
    xhr.setRequestHeader('Content-Type', 'application/octet-stream')
    xhr.setRequestHeader('X-Firmware-Name', firmwareFile.value.name)
    if (csrfToken.value) {
      xhr.setRequestHeader('X-CSRF-Token', csrfToken.value)
    }

    xhr.upload.onprogress = (event) => {
      if (event.lengthComputable) {
        uploadProgress.value = Math.round((event.loaded / event.total) * 100)
      }
    }

    xhr.onload = () => {
      uploading.value = false
      if (xhr.status >= 200 && xhr.status < 300) {
        uploadProgress.value = 100
        uploadMessage.value = 'Uploaded. Restarting P4.'
        window.setTimeout(checkFirmwareVersion, 5000)
      } else if (xhr.status === 401) {
        clearAuthenticatedRuntime('Session expired.')
        uploadError.value = 'Session expired.'
      } else if (xhr.status === 403) {
        uploadError.value = 'Security token expired. Sign in again.'
      } else {
        uploadError.value = xhr.responseText || `Upload failed (${xhr.status})`
      }
      resolve()
    }

    xhr.onerror = () => {
      uploading.value = false
      uploadError.value = 'Upload failed'
      resolve()
    }

    xhr.onabort = () => {
      uploading.value = false
      uploadError.value = 'Upload aborted'
      resolve()
    }

    xhr.send(firmwareFile.value)
  })
}

async function saveConfig(payload) {
  if (configSaving.value) {
    return false
  }

  configSaveError.value = ''
  configSaveMessage.value = ''
  configSaving.value = true

  try {
    const response = await apiFetch('/api/config', {
      method: 'PUT',
      headers: {
        'Content-Type': 'application/json',
      },
      body: JSON.stringify(payload),
    })

    config.value = await readJson(response, 'Configuration save')
    configSaveMessage.value = 'Configuration saved.'
    await checkFirmwareVersion()
    if (activePage.value === 'devices') {
      await fetchDeviceStates()
    }
    return true
  } catch (err) {
    configSaveError.value = err instanceof Error ? err.message : String(err)
    return false
  } finally {
    configSaving.value = false
  }
}

async function saveAndTestHa(payload) {
  const saved = await saveConfig(payload)
  if (saved) {
    await testHaConnection()
  }
}

async function finishSetup() {
  const saved = await saveConfig({ setupCompleted: true })
  if (saved) {
    setActivePage('mappings')
  }
}

function downloadJsonFile(payload, filename) {
  const blob = new Blob([`${JSON.stringify(payload, null, 2)}\n`], { type: 'application/json' })
  const url = URL.createObjectURL(blob)
  const anchor = document.createElement('a')
  anchor.href = url
  anchor.download = filename
  anchor.click()
  URL.revokeObjectURL(url)
}

function safeFilenamePart(value, fallback) {
  const normalized = String(value || '')
    .trim()
    .replace(/[^A-Za-z0-9._-]+/g, '-')
    .replace(/^-+|-+$/g, '')
  return normalized || fallback
}

async function downloadConfigBackup() {
  if (configBackupLoading.value || configRestoring.value) {
    return
  }

  configBackupError.value = ''
  configBackupMessage.value = ''
  configRestoreError.value = ''
  configBackupLoading.value = true

  try {
    const response = await apiFetch('/api/config/backup', { cache: 'no-store' })
    const payload = await readJson(response, 'Configuration backup')
    const device = safeFilenamePart(payload?.config?.bridge?.deviceName ?? config.value?.config?.deviceName, 'zigbee-mirror')
    const stamp = new Date().toISOString().replace(/[:.]/g, '-')
    downloadJsonFile(payload, `${device}-config-${stamp}.json`)
    configBackupMessage.value = 'Backup downloaded.'
  } catch (err) {
    configBackupError.value = err instanceof Error ? err.message : String(err)
  } finally {
    configBackupLoading.value = false
  }
}

function normalizeBackupSections(payload) {
  const root = payload?.config && (
    payload.kind ||
    payload.schemaVersion ||
    payload.config.bridge ||
    payload.config.h2Link ||
    payload.config.network ||
    payload.config.mqtt
  )
    ? payload.config
    : payload?.config ?? payload

  const bridge = root?.bridge ?? (
    root?.deviceName || root?.ha || root?.mappings ? root : null
  )
  const h2Link = root?.h2Link ?? root?.h2 ?? null
  const network = root?.network ?? root?.networkConfig?.config ?? (
    root?.mode || root?.ipv4 || root?.dns ? root : null
  )
  const mqttConfig = root?.mqtt ?? null

  return { bridge, h2Link, network, mqtt: mqttConfig }
}

async function putJson(url, payload, label) {
  const response = await apiFetch(url, {
    method: 'PUT',
    headers: {
      'Content-Type': 'application/json',
    },
    body: JSON.stringify(payload),
  })
  return readJson(response, label)
}

async function restoreConfigBackup(file) {
  if (!file || configRestoring.value || configBackupLoading.value) {
    return
  }

  configBackupError.value = ''
  configBackupMessage.value = ''
  configRestoreError.value = ''
  configRestoreMessage.value = ''
  configRestoring.value = true

  try {
    const text = await file.text()
    const payload = JSON.parse(text)
    const { bridge, h2Link: h2LinkConfig, network, mqtt: mqttConfig } = normalizeBackupSections(payload)
    const applied = []

    if (!bridge && !h2LinkConfig?.transport && !network && !mqttConfig) {
      throw new Error('Backup file does not contain a supported P4 configuration.')
    }

    if (bridge) {
      config.value = await putJson('/api/config', bridge, 'Bridge configuration restore')
      applied.push('bridge')
    }

    if (h2LinkConfig?.transport) {
      h2Link.value = await putJson('/api/h2/link-config', { transport: h2LinkConfig.transport }, 'H2 link restore')
      applied.push('H2 link')
    }

    if (network) {
      const networkPayload = await putJson('/api/network', network, 'Network configuration restore')
      applyNetworkPayload(networkPayload)
      applied.push('network')
    }

    if (mqttConfig) {
      mqtt.value = await putJson('/api/mqtt', mqttConfig, 'MQTT configuration restore')
      applied.push('MQTT')
    }

    await Promise.all([fetchH2Status(), fetchNetwork(), fetchMqtt(), checkFirmwareVersion()])
    if (activePage.value === 'devices') {
      await fetchDeviceStates()
    }

    const restartNeeded = Boolean(h2Link.value?.requiresRestart || networkConfig.value?.restartRequired)
    configRestoreMessage.value = restartNeeded
      ? `Restored ${applied.join(', ')}. Restart P4 to apply pending runtime changes.`
      : `Restored ${applied.join(', ')}.`
  } catch (err) {
    configRestoreError.value = err instanceof Error ? err.message : String(err)
  } finally {
    configRestoring.value = false
  }
}

async function saveMappings(mappings) {
  if (mappingsSaving.value) {
    return
  }

  mappingsSaveError.value = ''
  mappingsSaveMessage.value = ''
  mappingsSaving.value = true

  try {
    const response = await apiFetch('/api/mappings', {
      method: 'PUT',
      headers: {
        'Content-Type': 'application/json',
      },
      body: JSON.stringify({ mappings }),
    })

    const payload = await readJson(response, 'Mappings save')
    config.value = {
      ...(config.value ?? { setupRequired: true, config: {} }),
      config: {
        ...(config.value?.config ?? {}),
        mappings: payload.mappings ?? mappings,
      },
    }
    mappingsSaveMessage.value = mappingsSaveResultMessage(payload)
    if (payload?.h2Sync?.restartScheduled) {
      h2Status.value = {
        ...(h2Status.value ?? {}),
        reachable: false,
        message: 'H2 is restarting to rebuild Zigbee endpoints.',
      }
      window.setTimeout(fetchH2Status, 4000)
    } else {
      await fetchH2Status()
    }
    if (activePage.value === 'devices') {
      await fetchDeviceStates()
    }
  } catch (err) {
    mappingsSaveError.value = err instanceof Error ? err.message : String(err)
  } finally {
    mappingsSaving.value = false
  }
}

async function testHaConnection() {
  if (haConnectTesting.value) {
    return
  }

  haConnectError.value = ''
  haConnectResult.value = null
  haConnectTesting.value = true

  try {
    const response = await apiFetch('/api/ha/connect-test', {
      method: 'POST',
      headers: {
        'Content-Type': 'application/json',
      },
    })

    haConnectResult.value = await readJson(response, 'Home Assistant connection test')
    await checkFirmwareVersion()
  } catch (err) {
    haConnectError.value = err instanceof Error ? err.message : String(err)
  } finally {
    haConnectTesting.value = false
  }
}

async function fetchHaEntities(domain) {
  const response = await apiFetch(`/api/ha/entities?domain=${encodeURIComponent(domain)}`, { cache: 'no-store' })
  const payload = await readJson(response, `Home Assistant ${domain} entities`)
  haEntities.value = {
    ...haEntities.value,
    [domain]: Array.isArray(payload.entities) ? payload.entities : [],
  }
}

async function fetchAllHaEntities() {
  if (haEntitiesLoading.value) {
    return
  }

  haEntitiesError.value = ''
  haEntitiesLoading.value = true

  try {
    const response = await apiFetch('/api/ha/entities?domain=all', { cache: 'no-store' })
    const payload = await readJson(response, 'Home Assistant entities')
    haEntities.value = groupHaEntitiesByDomain(payload.entities)
  } catch (err) {
    haEntitiesError.value = err instanceof Error ? err.message : String(err)
  } finally {
    haEntitiesLoading.value = false
  }
}

async function fetchDeviceStates({ silent = false } = {}) {
  if (deviceStatesRequestInFlight) {
    return
  }

  deviceStatesRequestInFlight = true
  deviceStatesError.value = ''
  if (!silent) {
    deviceStatesLoading.value = true
  }

  try {
    const response = await apiFetch('/api/devices', { cache: 'no-store' })
    deviceStates.value = await readJson(response, 'Device states')
  } catch (err) {
    deviceStatesError.value = err instanceof Error ? err.message : String(err)
  } finally {
    deviceStatesRequestInFlight = false
    if (!silent) {
      deviceStatesLoading.value = false
    }
  }
}

async function refreshDevices() {
  await Promise.all([fetchDeviceStates(), fetchH2Status()])
}

function setDeviceCommandPending(entityId, pending) {
  const next = { ...deviceCommandPending.value }
  if (pending) {
    next[entityId] = true
  } else {
    delete next[entityId]
  }
  deviceCommandPending.value = next
}

async function setDeviceState(payload) {
  const entityId = payload?.entityId
  const state = payload?.state
  if (!entityId || !state || deviceCommandPending.value[entityId]) {
    return
  }

  deviceCommandError.value = ''
  deviceCommandMessage.value = ''
  setDeviceCommandPending(entityId, true)

  try {
    const response = await apiFetch('/api/devices', {
      method: 'POST',
      headers: {
        'Content-Type': 'application/json',
      },
      body: JSON.stringify({ entityId, state }),
    })
    const result = await readJson(response, 'Device state command')
    deviceCommandMessage.value = result?.message || `Device command sent: ${state}.`
    await refreshDevices()
  } catch (err) {
    deviceCommandError.value = err instanceof Error ? err.message : String(err)
  } finally {
    setDeviceCommandPending(entityId, false)
  }
}

function onH2FirmwareFileChange(event) {
  h2FirmwareFile.value = fileFromInputPayload(event)
  h2UploadError.value = ''
  h2UploadMessage.value = ''
  h2UploadProgress.value = 0
  resetH2UploadStats(h2FirmwareFile.value)
}

function resetH2UploadStats(file = null) {
  h2UploadStats.value = {
    loadedBytes: 0,
    totalBytes: Number(file?.size ?? 0),
    startedAt: 0,
    updatedAt: 0,
    finishedAt: 0,
  }
}

function startH2UploadStats(file) {
  const now = Date.now()
  h2UploadStats.value = {
    loadedBytes: 0,
    totalBytes: Number(file?.size ?? 0),
    startedAt: now,
    updatedAt: now,
    finishedAt: 0,
  }
}

function updateH2UploadStats(loadedBytes, totalBytes) {
  h2UploadStats.value = {
    ...h2UploadStats.value,
    loadedBytes: Math.max(0, Number(loadedBytes) || 0),
    totalBytes: Math.max(h2UploadStats.value.totalBytes, Number(totalBytes) || 0),
    updatedAt: Date.now(),
  }
}

function finishH2UploadStats() {
  h2UploadStats.value = {
    ...h2UploadStats.value,
    finishedAt: Date.now(),
  }
}

async function uploadH2Firmware() {
  if (!h2FirmwareFile.value || h2Uploading.value) {
    return
  }

  h2UploadError.value = ''
  h2UploadMessage.value = ''
  h2UploadProgress.value = 0
  startH2UploadStats(h2FirmwareFile.value)
  h2Uploading.value = true

  await new Promise((resolve) => {
    const xhr = new XMLHttpRequest()
    xhr.open('POST', '/api/firmware/h2', true)
    xhr.setRequestHeader('Content-Type', 'application/octet-stream')
    xhr.setRequestHeader('X-Firmware-Name', h2FirmwareFile.value.name)
    if (csrfToken.value) {
      xhr.setRequestHeader('X-CSRF-Token', csrfToken.value)
    }

    xhr.upload.onprogress = (event) => {
      const totalBytes = event.lengthComputable ? event.total : h2FirmwareFile.value?.size
      updateH2UploadStats(event.loaded, totalBytes)
      if (event.lengthComputable) {
        h2UploadProgress.value = Math.round((event.loaded / event.total) * 100)
      }
    }

    xhr.onload = () => {
      finishH2UploadStats()
      h2Uploading.value = false
      if (xhr.status >= 200 && xhr.status < 300) {
        h2UploadProgress.value = 100
        updateH2UploadStats(h2FirmwareFile.value.size, h2FirmwareFile.value.size)
        h2UploadMessage.value = 'Uploaded to H2. H2 is restarting.'
        window.setTimeout(fetchH2Status, 4000)
      } else if (xhr.status === 401) {
        clearAuthenticatedRuntime('Session expired.')
        h2UploadError.value = 'Session expired.'
      } else if (xhr.status === 403) {
        h2UploadError.value = 'Security token expired. Sign in again.'
      } else {
        h2UploadError.value = xhr.responseText || `H2 upload failed (${xhr.status})`
      }
      resolve()
    }

    xhr.onerror = () => {
      finishH2UploadStats()
      h2Uploading.value = false
      h2UploadError.value = 'H2 upload failed'
      resolve()
    }

    xhr.onabort = () => {
      finishH2UploadStats()
      h2Uploading.value = false
      h2UploadError.value = 'H2 upload aborted'
      resolve()
    }

    xhr.send(h2FirmwareFile.value)
  })
}

async function saveH2Link(transport) {
  if (!transport || h2LinkSaving.value) {
    return
  }

  h2LinkError.value = ''
  h2LinkMessage.value = ''
  p4RestartError.value = ''
  p4RestartMessage.value = ''
  h2LinkSaving.value = true

  try {
    const response = await apiFetch('/api/h2/link-config', {
      method: 'PUT',
      headers: {
        'Content-Type': 'application/json',
      },
      body: JSON.stringify({ transport }),
    })

    h2Link.value = await readJson(response, 'H2 link save')
    h2LinkMessage.value = 'H2 connection saved. Restart P4 to apply USB role changes.'
    if (health.value) {
      health.value = { ...health.value, h2LinkTransport: h2Link.value.transport }
    }
    await fetchH2Status()
  } catch (err) {
    h2LinkError.value = err instanceof Error ? err.message : String(err)
  } finally {
    h2LinkSaving.value = false
  }
}

async function restartP4() {
  if (p4Restarting.value) {
    return
  }

  p4RestartError.value = ''
  p4RestartMessage.value = ''
  p4Restarting.value = true

  try {
    const response = await apiFetch('/api/p4/restart', {
      method: 'POST',
      headers: {
        'Content-Type': 'application/json',
      },
    })

    await readJson(response, 'P4 restart')
    p4RestartMessage.value = 'Restarting P4.'
    window.setTimeout(checkFirmwareVersion, 5000)
  } catch (err) {
    p4RestartError.value = err instanceof Error ? err.message : String(err)
  } finally {
    p4Restarting.value = false
  }
}

async function restartH2() {
  if (h2Restarting.value) {
    return
  }

  h2RestartError.value = ''
  h2RestartMessage.value = ''
  h2Restarting.value = true

  try {
    const response = await apiFetch('/api/h2/restart', {
      method: 'POST',
      headers: {
        'Content-Type': 'application/json',
      },
    })

    const result = await readJson(response, 'H2 restart')
    h2RestartMessage.value = result?.message || 'Restarting H2.'
    h2Status.value = {
      ...(h2Status.value ?? {}),
      reachable: false,
      message: 'H2 is restarting.',
    }
    window.setTimeout(fetchH2Status, 4000)
  } catch (err) {
    h2RestartError.value = err instanceof Error ? err.message : String(err)
  } finally {
    h2Restarting.value = false
  }
}

async function refreshOtaStatus() {
  try {
    const response = await apiFetch('/api/ota/status', { cache: 'no-store' })
    ota.value = await readJson(response, 'OTA status')
  } catch {
    // Background refresh keeps the last known status until the next successful request.
  }
}

async function refreshOnlineUpdate({ silent = true } = {}) {
  if (!silent) onlineUpdateLoading.value = true
  try {
    const response = await apiFetch('/api/update', { cache: 'no-store' })
    onlineUpdate.value = await readJson(response, 'Online update status')
    if (onlineUpdate.value?.busy) scheduleOnlineUpdatePoll()
  } catch (err) {
    if (!silent) onlineUpdateActionError.value = err instanceof Error ? err.message : String(err)
  } finally {
    if (!silent) onlineUpdateLoading.value = false
  }
}

function stopOnlineUpdatePoll() {
  if (onlineUpdatePollTimer) {
    window.clearTimeout(onlineUpdatePollTimer)
    onlineUpdatePollTimer = 0
  }
}

function scheduleOnlineUpdatePoll() {
  stopOnlineUpdatePoll()
  onlineUpdatePollTimer = window.setTimeout(async () => {
    onlineUpdatePollTimer = 0
    await refreshOnlineUpdate()
  }, 1000)
}

async function saveOnlineUpdateSettings(settings) {
  onlineUpdateSaving.value = true
  onlineUpdateActionError.value = ''
  try {
    const response = await apiFetch('/api/update', {
      method: 'PUT',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify(settings),
    })
    onlineUpdate.value = await readJson(response, 'Online update settings')
    showSnackbar(t('firmware.online.settingsSaved'))
  } catch (err) {
    onlineUpdateActionError.value = err instanceof Error ? err.message : String(err)
  } finally {
    onlineUpdateSaving.value = false
  }
}

async function runOnlineUpdateAction(action, options = {}) {
  onlineUpdateActionError.value = ''
  try {
    const payload = { action }
    if (action === 'install' && options?.force === true) payload.force = true
    const response = await apiFetch('/api/update', {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify(payload),
    })
    onlineUpdate.value = await readJson(response, 'Online update action')
    scheduleOnlineUpdatePoll()
  } catch (err) {
    onlineUpdateActionError.value = err instanceof Error ? err.message : String(err)
  }
}

async function refreshRuntimeState() {
  if (
    automaticRefreshInFlight
    || !authAuthenticated.value
    || document.hidden
    || refreshIntervalMs.value <= 0
  ) {
    return
  }

  automaticRefreshInFlight = true
  try {
    const requests = [
      checkFirmwareVersion(),
      fetchH2Status({ silent: true }),
    ]

    if (activePage.value === 'overview' || activePage.value === 'firmware' || activePage.value === 'diagnostics') {
      requests.push(refreshOtaStatus())
    }
    if (activePage.value === 'firmware') {
      requests.push(refreshOnlineUpdate())
    }
    if (activePage.value === 'devices') {
      requests.push(fetchDeviceStates({ silent: true }))
    }
    if (activePage.value === 'connections' || activePage.value === 'diagnostics') {
      requests.push(fetchUsbDevices({ silent: true }))
    }
    if (activePage.value === 'mqtt') {
      requests.push(fetchMqtt({ silent: true }))
    }
    if (activePage.value === 'diagnostics' && !p4LogsStreaming.value) {
      requests.push(fetchP4Logs({ silent: true }))
    }

    await Promise.allSettled(requests)
  } finally {
    automaticRefreshInFlight = false
  }
}

function stopAutomaticRefresh() {
  if (automaticRefreshTimer) {
    window.clearInterval(automaticRefreshTimer)
    automaticRefreshTimer = 0
  }
}

function startAutomaticRefresh() {
  stopAutomaticRefresh()
  if (!authAuthenticated.value || document.hidden || refreshIntervalMs.value <= 0) {
    return
  }

  automaticRefreshTimer = window.setInterval(refreshRuntimeState, refreshIntervalMs.value)
}

function stopP4LogsStream() {
  if (p4LogsEventSource) {
    p4LogsEventSource.close()
    p4LogsEventSource = null
  }
  p4LogsStreaming.value = false
}

function startP4LogsStream() {
  if (p4LogsEventSource || typeof window.EventSource !== 'function') {
    return
  }

  const since = p4Logs.value?.lastSequence ?? 0
  const source = new window.EventSource(`/api/p4/logs/events?since=${encodeURIComponent(since)}`)
  p4LogsEventSource = source

  source.addEventListener('open', () => {
    p4LogsStreaming.value = true
    p4LogsError.value = ''
  })
  source.addEventListener('hello', handleP4LogHello)
  source.addEventListener('log', handleP4LogEvent)
  source.addEventListener('overflow', handleP4LogOverflow)
  source.addEventListener('close', () => {
    stopP4LogsStream()
    if (activePage.value === 'diagnostics' && !document.hidden) {
      window.setTimeout(startP4LogsStream, 1000)
    }
  })
  source.addEventListener('error', () => {
    p4LogsStreaming.value = false
    p4LogsError.value = 'P4 log stream disconnected; reconnecting.'
  })
}

function setActivePage(id) {
  const item = findNavigationItem(id, visibleNavigationItems.value)
  activePage.value = item.id

  if (item.route && window.location.hash !== item.route) {
    window.history.replaceState(null, '', item.route)
  }

  if (item.id === 'devices') {
    fetchDeviceStates()
  }

  if (item.id === 'mqtt') {
    fetchMqtt()
  }

  if (item.id === 'diagnostics') {
    fetchP4Logs().finally(() => {
      startP4LogsStream()
    })
  } else {
    stopP4LogsStream()
  }
}

function runWithUnsavedChangesGuard(action) {
  if (!hasUnsavedChanges.value) {
    action()
    return
  }

  protectedAction = action
  unsavedChangesDialogOpen.value = true
}

function requestPageNavigation(id) {
  if (id === activePage.value) {
    return
  }
  runWithUnsavedChangesGuard(() => setActivePage(id))
}

function requestLogout() {
  runWithUnsavedChangesGuard(logout)
}

function cancelProtectedAction() {
  protectedAction = null
  unsavedChangesDialogOpen.value = false
}

function discardChangesAndContinue() {
  const action = protectedAction
  discardAllChanges()
  protectedAction = null
  unsavedChangesDialogOpen.value = false
  action?.()
}

function keepActivePageVisible() {
  if (!flattenNavigationItems(visibleNavigationItems.value).some((item) => item.id === activePage.value)) {
    setActivePage('overview')
  }
}

function restorePageFromHash() {
  const id = window.location.hash.replace('#', '')
  if (id) {
    setActivePage(id)
  }
}

function reloadUi() {
  const hash = window.location.hash
  window.location.replace(`${window.location.pathname}?ui_reload=${Date.now()}${hash}`)
}

function requestUiReload() {
  runWithUnsavedChangesGuard(reloadUi)
}

function onBeforeUnload(event) {
  if (!hasUnsavedChanges.value) {
    return
  }
  event.preventDefault()
  event.returnValue = ''
}

function onVisibilityChange() {
  if (!authAuthenticated.value) {
    return
  }

  if (document.hidden) {
    stopAutomaticRefresh()
    stopOnlineUpdatePoll()
    stopZigbeePairingStatusPolling()
    stopH2ZigbeeScanStatusPolling()
    stopP4LogsStream()
    return
  }

  startAutomaticRefresh()
  const resumeOperationPolling = () => {
    if (shouldPollZigbeePairingStatus()) {
      startZigbeePairingStatusPolling()
    }
    if (h2ZigbeeScanInProgress()) {
      startH2ZigbeeScanStatusPolling()
    }
  }

  if (refreshIntervalMs.value > 0) {
    refreshRuntimeState().finally(resumeOperationPolling)
  } else if (shouldPollZigbeePairingStatus() || h2ZigbeeScanInProgress()) {
    fetchH2Status({ silent: true }).finally(resumeOperationPolling)
  }

  if (activePage.value === 'diagnostics') {
    startP4LogsStream()
  }
}

function onWindowFocus() {
  if (!document.hidden && refreshIntervalMs.value > 0) {
    refreshRuntimeState()
  }
}

watch([authAuthenticated, refreshIntervalMs], startAutomaticRefresh)
watch(uiMode, keepActivePageVisible)

onMounted(() => {
  restorePageFromHash()
  initializeApp()
  window.addEventListener('focus', onWindowFocus)
  window.addEventListener('beforeunload', onBeforeUnload)
  document.addEventListener('visibilitychange', onVisibilityChange)
})

onBeforeUnmount(() => {
  stopOnlineUpdatePoll()
  stopAutomaticRefresh()
  stopZigbeePairingStatusPolling()
  stopH2ZigbeeScanStatusPolling()
  stopP4LogsStream()
  window.removeEventListener('focus', onWindowFocus)
  window.removeEventListener('beforeunload', onBeforeUnload)
  document.removeEventListener('visibilitychange', onVisibilityChange)
})
</script>

<template>
  <v-app :theme="theme" class="zigbee-mirror-app">
  <section v-if="!authReady" class="auth-shell">
    <v-card width="420" max-width="100%" class="d-flex flex-column ga-4 pa-6">
      <div class="d-flex flex-column">
        <span class="text-overline text-medium-emphasis">{{ t('app.context') }}</span>
        <h1 class="text-h4">{{ t('app.name') }}</h1>
      </div>
      <p class="text-medium-emphasis">{{ t('common.loading') }}</p>
    </v-card>
  </section>

  <section v-else-if="!authAuthenticated" class="auth-shell">
    <v-card tag="form" width="420" max-width="100%" class="d-flex flex-column ga-4 pa-6" @submit.prevent="submitAuth">
      <div class="d-flex flex-column">
        <span class="text-overline text-medium-emphasis">{{ t('app.context') }}</span>
        <h1 class="text-h4">{{ authConfigured ? t('auth.signIn') : t('auth.createAdminPassword') }}</h1>
      </div>

      <v-text-field
        v-model="authPassword"
        :label="t('auth.adminPassword')"
        type="password"
        :autocomplete="authConfigured ? 'current-password' : 'new-password'"
        autofocus
        hide-details
      />

      <v-text-field
        v-if="!authConfigured"
        v-model="authPasswordConfirm"
        :label="t('auth.confirmPassword')"
        type="password"
        autocomplete="new-password"
        hide-details
      />

      <v-alert v-if="authError" :title="t('auth.failed')" :text="authError" type="error" role="alert" />

      <v-btn color="primary" variant="flat" type="submit" :loading="authLoading" :disabled="authLoading" block>
        {{ authConfigured ? t('auth.signIn') : t('auth.createPassword') }}
      </v-btn>
    </v-card>
  </section>

  <AppLayout
    v-else
    :navigation-items="visibleNavigationItems"
    :active-id="currentPage.id"
    show-logout
    @navigate="requestPageNavigation"
    @logout="requestLogout"
  >
    <FirmwareUpdateNotice
      v-if="firmwareUpdateAvailable"
      :current-version="initialFirmwareVersion"
      :detected-version="detectedFirmwareVersion"
      @reload="requestUiReload"
    />

    <v-alert v-if="error" :title="t('common.requestFailed')" :text="error" type="error" role="alert" />

    <OverviewPage
      v-if="currentPage.id === 'overview'"
      :health="health"
      :config="config"
      :h2-link="h2Link"
      :h2-status="h2Status"
      :ota="ota"
      :ui-mode="uiMode"
      :loading="loading"
      @navigate="requestPageNavigation"
    />

    <SetupPage
      v-else-if="currentPage.id === 'setup'"
      :health="health"
      :config="config"
      :h2-link="h2Link"
      :h2-status="h2Status"
      :ui-mode="uiMode"
      :saving="configSaving"
      :save-error="configSaveError"
      :ha-connect-testing="haConnectTesting"
      :ha-connect-error="haConnectError"
      :ha-connect-result="haConnectResult"
      :h2-status-loading="h2StatusLoading"
      :h2-status-error="h2StatusError"
      @navigate="requestPageNavigation"
      @save-and-test="saveAndTestHa"
      @finish-setup="finishSetup"
      @refresh-h2-status="fetchH2Status"
    />

    <MappingsPage
      v-else-if="currentPage.id === 'mappings'"
      :config="config"
      :ui-mode="uiMode"
      :saving="mappingsSaving"
      :save-error="mappingsSaveError"
      :ha-entities="haEntities"
      :ha-entities-loading="haEntitiesLoading"
      :ha-entities-error="haEntitiesError"
      @save="saveMappings"
      @refresh-entities="fetchAllHaEntities"
    />

    <DeviceStatePage
      v-else-if="currentPage.id === 'devices'"
      :device-states="deviceStates"
      :config="config"
      :health="health"
      :h2-link="h2Link"
      :h2-status="h2Status"
      :loading="deviceStatesLoading"
      :error="deviceStatesError"
      :command-pending="deviceCommandPending"
      :command-error="deviceCommandError"
      @navigate="requestPageNavigation"
      @refresh="refreshDevices"
      @set-state="setDeviceState"
    />

    <NetworkPage
      v-else-if="currentPage.id === 'network'"
      :network-config="networkConfig"
      :network-status="networkStatus"
      :loading="loading || networkConfigLoading || networkStatusLoading"
      :saving="networkConfigSaving"
      :restarting="p4Restarting"
      :save-error="networkConfigSaveError"
      :restart-error="p4RestartError"
      :network-config-error="networkConfigError"
      :network-status-error="networkStatusError"
      @save="saveNetworkConfig"
      @restart="restartP4"
      @refresh="refreshNetwork"
    />

    <MqttPage
      v-else-if="currentPage.id === 'mqtt'"
      :mqtt="mqtt"
      :loading="mqttLoading"
      :saving="mqttSaving"
      :load-error="mqttLoadError"
      :save-error="mqttSaveError"
      @save="saveMqtt"
      @refresh="fetchMqtt"
    />

    <FirmwarePage
      v-else-if="currentPage.id === 'firmware'"
      :ota="ota"
      :online-update="onlineUpdate"
      :online-update-loading="onlineUpdateLoading"
      :online-update-saving="onlineUpdateSaving"
      :online-update-error="onlineUpdateActionError"
      :firmware-file="firmwareFile"
      :upload-error="uploadError"
      :upload-progress="uploadProgress"
      :uploading="uploading"
      :h2-link="h2Link"
      :h2-status="h2Status"
      :h2-firmware-file="h2FirmwareFile"
      :h2-upload-error="h2UploadError"
      :h2-upload-progress="h2UploadProgress"
      :h2-upload-stats="h2UploadStats"
      :h2-uploading="h2Uploading"
      :backup-loading="configBackupLoading"
      :backup-error="configBackupError"
      :restoring="configRestoring"
      :restore-error="configRestoreError"
      :ui-mode="uiMode"
      @file-change="onFirmwareFileChange"
      @upload="uploadFirmware"
      @h2-file-change="onH2FirmwareFileChange"
      @h2-upload="uploadH2Firmware"
      @backup="downloadConfigBackup"
      @restore="restoreConfigBackup"
      @online-settings="saveOnlineUpdateSettings"
      @online-check="runOnlineUpdateAction('check')"
      @online-install="runOnlineUpdateAction('install', $event)"
    />

    <H2ConnectionPage
      v-else-if="currentPage.id === 'connections'"
      :health="health"
      :config="config"
      :h2-link="h2Link"
      :h2-status="h2Status"
      :ui-mode="uiMode"
      :saving="h2LinkSaving"
      :restarting="p4Restarting"
      :save-error="h2LinkError"
      :restart-error="p4RestartError"
      :h2-restarting="h2Restarting"
      :h2-restart-error="h2RestartError"
      :h2-status-error="h2StatusError"
      :h2-status-loading="h2StatusLoading"
      :zigbee-pairing="zigbeePairing"
      :zigbee-pair-error="zigbeePairError"
      :h2-zigbee-scanning="h2ZigbeeScanning"
      :h2-zigbee-scan-error="h2ZigbeeScanError"
      :zigbee-network-action="zigbeeNetworkAction"
      :zigbee-network-action-error="zigbeeNetworkActionError"
      :usb-devices="usbDevices"
      :usb-devices-error="usbDevicesError"
      :usb-devices-loading="usbDevicesLoading"
      @save="saveH2Link"
      @restart="restartP4"
      @restart-h2="restartH2"
      @start-zigbee-pairing="startZigbeePairing"
      @start-h2-zigbee-scan="startH2ZigbeeScan"
      @disconnect-zigbee-network="disconnectZigbeeNetwork"
      @reconnect-zigbee-network="reconnectZigbeeNetwork"
      @refresh-h2-status="fetchH2Status"
      @refresh-usb-devices="fetchUsbDevices"
    />

    <DiagnosticsPage
      v-else-if="currentPage.id === 'diagnostics'"
      :health="health"
      :config="config"
      :ota="ota"
      :h2-link="h2Link"
      :h2-status="h2Status"
      :network-status="networkStatus"
      :mqtt="mqtt"
      :usb-devices="usbDevices"
      :p4-logs="p4Logs"
      :loading="loading"
      :h2-status-error="h2StatusError"
      :network-status-error="networkStatusError"
      :mqtt-error="mqttLoadError"
      :usb-devices-error="usbDevicesError"
      :p4-logs-error="p4LogsError"
      :p4-logs-loading="p4LogsLoading"
      :p4-logs-streaming="p4LogsStreaming"
      @refresh="load"
      @refresh-logs="fetchP4Logs"
    />
  </AppLayout>
  <AppSnackbar />
  <UnsavedChangesDialog
    :model-value="unsavedChangesDialogOpen"
    :labels="dirtyLabels"
    @cancel="cancelProtectedAction"
    @discard="discardChangesAndContinue"
  />
  </v-app>
</template>

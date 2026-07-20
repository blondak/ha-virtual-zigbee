<script setup>
import { computed, ref, watch } from 'vue'
import {
  Activity,
  Cable,
  Download,
  FileText,
  FolderOpen,
  FlaskConical,
  Globe,
  Home,
  KeyRound,
  Lock,
  RefreshCw,
  Save,
  Shield,
  Undo2,
  Upload,
  Waypoints,
} from '@lucide/vue'
import PageHeader from '../components/ui/PageHeader.vue'
import StatusSummaryCard from '../components/ui/StatusSummaryCard.vue'
import { useBridgeStatus } from '../composables/useBridgeStatus'
import { useUnsavedChanges } from '../composables/useUnsavedChanges'
import { toneColor } from '../utils/vuetifyTone'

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
  saving: {
    type: Boolean,
    default: false,
  },
  saveError: {
    type: String,
    default: '',
  },
  haConnectTesting: {
    type: Boolean,
    default: false,
  },
  haConnectError: {
    type: String,
    default: '',
  },
  haConnectResult: {
    type: Object,
    default: null,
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
})

const emit = defineEmits({
  navigate: (id) => typeof id === 'string' && id.length > 0,
  save: (payload) => typeof payload === 'object' && payload !== null,
  backup: null,
  restore: (file) => typeof File === 'undefined' || file instanceof File,
  testHa: null,
})

const deviceName = ref('Zigbee Mirror')
const haUrl = ref('')
const haConnectAddress = ref('')
const haToken = ref('')
const haTlsMode = ref('system')
const haWebSocketTlsMode = ref('inherit')
const haCaCertPem = ref('')
const haSkipCertCommonNameCheck = ref(false)
const restoreFile = ref(null)
const advancedConnectionPanels = ref(null)

const tlsModeOptions = [
  { value: 'system', label: 'System CA bundle' },
  { value: 'custom_ca', label: 'Custom CA / self-signed' },
  { value: 'insecure', label: 'Insecure' },
]

const webSocketTlsModeOptions = [
  { value: 'inherit', label: 'Inherit TLS verification' },
  { value: 'system', label: 'System CA bundle' },
  { value: 'custom_ca', label: 'Custom CA / self-signed' },
  { value: 'insecure', label: 'Insecure' },
]

const haConfig = computed(() => props.config?.config?.ha ?? {})
const haConfigured = computed(() => Boolean(haConfig.value.tokenConfigured))
const haCaConfigured = computed(() => Boolean(haConfig.value.caCertConfigured))
const haCaLabel = computed(() => (haCaConfigured.value ? `${haConfig.value.caCertBytes ?? 0} bytes` : 'not configured'))
const haTestTone = computed(() => (props.haConnectResult?.connected ? 'success' : 'warning'))
const haTestLabel = computed(() => {
  if (!props.haConnectResult) {
    return 'not tested'
  }
  return props.haConnectResult.connected ? 'connected' : 'failed'
})
const advancedConnectionConfigured = computed(() => Boolean(
  haConfig.value.connectAddress ||
  (haConfig.value.tlsMode && haConfig.value.tlsMode !== 'system') ||
  (haConfig.value.webSocketTlsMode && haConfig.value.webSocketTlsMode !== 'inherit') ||
  haConfig.value.caCertConfigured ||
  haConfig.value.skipCertCommonNameCheck,
))
const { mappings, statusItems: bridgeStatusItems } = useBridgeStatus(props)
const readinessItems = computed(() => [
  ...bridgeStatusItems.value,
  {
    id: 'mappings',
    label: 'Mappings',
    value: String(mappings.value.length),
    detail: mappings.value.length > 0 ? 'Endpoint plan stored' : 'No mappings yet',
    tone: mappings.value.length > 0 ? 'success' : 'warning',
    status: mappings.value.length > 0 ? 'Mapped' : 'Empty',
    icon: Waypoints,
    progress: mappings.value.length > 0 ? 100 : 34,
  },
])

const storedValueItems = computed(() => [
  { label: 'URL', value: props.config?.config?.ha?.url || 'not configured', icon: Globe },
  { label: 'Connect address', value: props.config?.config?.ha?.connectAddress || 'not configured', icon: Cable },
  { label: 'Token', value: haConfigured.value ? 'configured' : 'missing', icon: KeyRound },
  { label: 'TLS verification', value: haConfig.value.tlsMode || 'system', icon: Shield },
  { label: 'WebSocket TLS', value: haConfig.value.webSocketTlsMode || 'inherit', icon: Lock },
  { label: 'CA Certificate', value: haCaLabel.value, icon: FileText },
  { label: 'Runtime', value: props.health?.ha ?? 'unknown', icon: Activity },
  { label: 'Connection test', value: haTestLabel.value, icon: FlaskConical },
])

const dirty = computed(() => JSON.stringify(currentConfigurationState()) !== JSON.stringify(storedConfigurationState()))
const { discardChanges } = useUnsavedChanges({
  id: 'setup',
  label: 'Setup',
  isDirty: dirty,
  onDiscard: resetConfigurationState,
})

watch(
  () => props.config,
  resetConfigurationState,
  { immediate: true },
)

function storedConfigurationState(config = props.config) {
  return {
    deviceName: config?.config?.deviceName || 'Zigbee Mirror',
    haUrl: config?.config?.ha?.url || '',
    haConnectAddress: config?.config?.ha?.connectAddress || '',
    haToken: '',
    haTlsMode: config?.config?.ha?.tlsMode || 'system',
    haWebSocketTlsMode: config?.config?.ha?.webSocketTlsMode || 'inherit',
    haCaCertPem: '',
    haSkipCertCommonNameCheck: Boolean(config?.config?.ha?.skipCertCommonNameCheck),
  }
}

function currentConfigurationState() {
  return {
    deviceName: deviceName.value,
    haUrl: haUrl.value,
    haConnectAddress: haConnectAddress.value,
    haToken: haToken.value,
    haTlsMode: haTlsMode.value,
    haWebSocketTlsMode: haWebSocketTlsMode.value,
    haCaCertPem: haCaCertPem.value,
    haSkipCertCommonNameCheck: haSkipCertCommonNameCheck.value,
  }
}

function resetConfigurationState(config = props.config) {
  const state = storedConfigurationState(config)
  deviceName.value = state.deviceName
  haUrl.value = state.haUrl
  haConnectAddress.value = state.haConnectAddress
  haToken.value = state.haToken
  haTlsMode.value = state.haTlsMode
  haWebSocketTlsMode.value = state.haWebSocketTlsMode
  haCaCertPem.value = state.haCaCertPem
  haSkipCertCommonNameCheck.value = state.haSkipCertCommonNameCheck
  advancedConnectionPanels.value = advancedConnectionConfigured.value ? 'advanced' : null
}

function normalizePem(value) {
  return value.trim().replace(/\r\n/g, '\n')
}

function saveConfiguration() {
  const effectiveWebSocketTlsMode = haWebSocketTlsMode.value === 'inherit'
    ? haTlsMode.value
    : haWebSocketTlsMode.value
  const hostnameCheckApplies = haTlsMode.value !== 'insecure' || effectiveWebSocketTlsMode !== 'insecure'
  const ha = {
    url: haUrl.value.trim(),
    connectAddress: haConnectAddress.value.trim(),
    tlsMode: haTlsMode.value,
    webSocketTlsMode: haWebSocketTlsMode.value,
    skipCertCommonNameCheck: hostnameCheckApplies
      ? haSkipCertCommonNameCheck.value
      : true,
  }

  if (haToken.value.trim()) {
    ha.token = haToken.value.trim()
  }

  if (haTlsMode.value === 'custom_ca' || haWebSocketTlsMode.value === 'custom_ca') {
    const caCertPem = normalizePem(haCaCertPem.value)
    if (caCertPem) {
      ha.caCertPem = caCertPem
    }
  } else {
    ha.caCertConfigured = false
  }

  emit('save', {
    deviceName: deviceName.value.trim() || 'Zigbee Mirror',
    ha,
  })
}

function restoreConfiguration() {
  if (!restoreFile.value) {
    return
  }
  emit('restore', restoreFile.value)
}

</script>

<template>
  <div class="page-stack">
    <PageHeader title="Setup" subtitle="Installation readiness and required actions" />

    <section class="setup-dashboard-grid" aria-label="Setup readiness">
      <StatusSummaryCard v-for="item in readinessItems" :key="item.id" :item="item" />
    </section>

    <v-card class="panel-card setup-primary-card">
      <v-card-item>
        <template #prepend>
          <v-avatar color="primary" variant="tonal" size="42">
            <Home :size="22" />
          </v-avatar>
        </template>
        <v-card-title>Home Assistant</v-card-title>
      </v-card-item>
      <v-card-text>
        <form class="firmware-form" @submit.prevent="saveConfiguration">
          <fieldset class="form-section setup-form-section">
            <legend>Required connection</legend>

            <v-text-field v-model="deviceName" label="Device name" maxlength="32" :disabled="saving" hint="Shown in local UI and backup metadata." persistent-hint />

            <v-text-field v-model="haUrl" label="Home Assistant URL" type="url" maxlength="160" placeholder="https://homeassistant.local:8123" :disabled="saving" hint="Use the public HA URL, including scheme and port." persistent-hint />

            <v-text-field
              v-model="haToken"
              label="Long-lived access token"
              type="password"
              maxlength="512"
              autocomplete="new-password"
              :placeholder="haConfigured ? 'Configured; leave blank to keep current token' : 'Paste token'"
              :disabled="saving"
              hint="Leave blank to keep the currently stored token."
              persistent-hint
            />
          </fieldset>

          <v-expansion-panels v-model="advancedConnectionPanels" class="advanced-connection-panel" variant="accordion">
            <v-expansion-panel value="advanced">
              <v-expansion-panel-title>Advanced connection</v-expansion-panel-title>
              <v-expansion-panel-text>
                <div class="form-section setup-form-section">
                  <v-text-field v-model="haConnectAddress" label="Connect address" maxlength="96" placeholder="192.168.1.50 or 192.168.1.50:8123" :disabled="saving" hint="Optional direct host/IP when DNS or certificate hostname differs." persistent-hint />

                  <v-row dense>
                    <v-col cols="12" md="6">
                      <v-select v-model="haTlsMode" label="TLS verification" :items="tlsModeOptions" item-title="label" item-value="value" :disabled="saving" hide-details />
                    </v-col>
                    <v-col cols="12" md="6">
                      <v-select v-model="haWebSocketTlsMode" label="WebSocket TLS verification" :items="webSocketTlsModeOptions" item-title="label" item-value="value" :disabled="saving" hide-details />
                    </v-col>
                  </v-row>

                  <v-textarea
                    v-if="haTlsMode === 'custom_ca' || haWebSocketTlsMode === 'custom_ca'"
                    v-model="haCaCertPem"
                    label="Custom CA certificate"
                    rows="8"
                    maxlength="3900"
                    spellcheck="false"
                    :placeholder="haCaConfigured ? 'Configured; leave blank to keep current certificate' : '-----BEGIN CERTIFICATE-----'"
                    :disabled="saving"
                    hint="Paste your CA certificate when using custom verification."
                    persistent-hint
                  />

                  <v-checkbox
                    v-if="haTlsMode !== 'insecure' || (haWebSocketTlsMode !== 'inherit' && haWebSocketTlsMode !== 'insecure')"
                    v-model="haSkipCertCommonNameCheck"
                    class="setup-checkbox"
                    color="primary"
                    label="Skip hostname check"
                    :disabled="saving"
                    hide-details
                  />

                  <v-alert v-if="haTlsMode === 'insecure'" text="Certificate verification is disabled." type="warning" />
                  <v-alert v-if="haWebSocketTlsMode === 'insecure'" text="WebSocket certificate verification is disabled." type="warning" />
                </div>
              </v-expansion-panel-text>
            </v-expansion-panel>
          </v-expansion-panels>

          <div class="button-row">
            <v-btn color="primary" variant="flat" type="submit" :loading="saving" :disabled="saving || !dirty">
              <template #prepend>
                <Save :size="17" />
              </template>
              Save Configuration
            </v-btn>
            <v-btn variant="text" :disabled="saving || !dirty" @click="discardChanges">
              <template #prepend>
                <Undo2 :size="17" />
              </template>
              Discard
            </v-btn>
          </div>

          <v-alert v-if="saveError" title="Configuration save failed" :text="saveError" type="error" role="alert" />
        </form>
      </v-card-text>
    </v-card>

    <v-card class="panel-card">
      <v-card-item>
        <v-card-title>Stored Values</v-card-title>
        <template #append>
          <v-btn variant="outlined" size="small" :loading="haConnectTesting" :disabled="haConnectTesting || !haConfigured" @click="$emit('testHa')">
            <template #prepend>
              <RefreshCw :size="16" :class="{ 'is-spinning': haConnectTesting }" />
            </template>
            Test HA
          </v-btn>
        </template>
      </v-card-item>
      <v-card-text>
        <div class="setup-stored-grid">
          <div v-for="item in storedValueItems" :key="item.label" class="setup-stored-item">
            <component :is="item.icon" :size="23" aria-hidden="true" />
            <div>
              <span>{{ item.label }}</span>
              <strong>{{ item.value }}</strong>
            </div>
          </div>
        </div>

        <div v-if="haConnectResult" class="mode-status-row">
          <v-chip size="small" :color="toneColor(haTestTone)">{{ haTestLabel }}</v-chip>
          <v-chip size="small" color="secondary">{{ haConnectResult.status ? `HTTP ${haConnectResult.status}` : 'no status' }}</v-chip>
          <v-chip size="small" color="secondary">{{ `${haConnectResult.bodyBytes ?? 0} bytes` }}</v-chip>
          <v-chip size="small" color="secondary">{{ haConnectResult.request?.usesConnectAddress ? 'connect address' : 'configured host' }}</v-chip>
        </div>
        <div v-if="haConnectResult?.request" class="detail-grid">
          <div>
            <span>Request URL</span>
            <strong>{{ haConnectResult.request.url || 'not reported' }}</strong>
          </div>
          <div>
            <span>Connect endpoint</span>
            <strong>{{ haConnectResult.request.connectHost || 'not reported' }}:{{ haConnectResult.request.connectPort || 0 }}</strong>
          </div>
          <div>
            <span>Address type</span>
            <strong>{{ haConnectResult.request.addrType || 'unspec' }}</strong>
          </div>
          <div>
            <span>Host header</span>
            <strong>{{ haConnectResult.request.hostHeader || 'default' }}</strong>
          </div>
          <div>
            <span>TLS hostname</span>
            <strong>{{ haConnectResult.request.tlsCommonName || 'default' }}</strong>
          </div>
          <div>
            <span>Socket error</span>
            <strong>{{ haConnectResult.transport?.socketErrno ? `${haConnectResult.transport.socketErrno} ${haConnectResult.transport.socketError || ''}` : 'none' }}</strong>
          </div>
          <div>
            <span>ESP-TLS error</span>
            <strong>{{ haConnectResult.transport?.espTlsErrorName || 'none' }}</strong>
          </div>
          <div>
            <span>TLS code</span>
            <strong>{{ haConnectResult.transport?.tlsCode ?? 0 }}</strong>
          </div>
          <div>
            <span>TLS flags</span>
            <strong>{{ haConnectResult.transport?.tlsFlags ?? 0 }}</strong>
          </div>
        </div>
        <v-alert v-if="haConnectResult?.message" :text="haConnectResult.message" :type="haConnectResult.connected ? 'success' : 'warning'" />
        <v-alert v-if="haConnectError" title="Home Assistant test failed" :text="haConnectError" type="error" role="alert" />
      </v-card-text>
    </v-card>

    <v-card class="panel-card">
      <v-card-item>
        <v-card-title>Backup and Restore</v-card-title>
        <v-card-subtitle>P4 local settings archive</v-card-subtitle>
      </v-card-item>
      <v-card-text>
      <div class="button-row">
        <v-btn variant="outlined" :loading="backupLoading" :disabled="backupLoading || restoring" @click="$emit('backup')">
          <template #prepend>
            <Download :size="17" />
          </template>
          Download Backup
        </v-btn>
      </div>

      <form class="firmware-form" @submit.prevent="restoreConfiguration">
        <v-file-input
          class="setup-file-input"
          label="Backup file"
          accept="application/json,.json"
          :prepend-icon="null"
          :disabled="restoring"
          hide-details
          @update:model-value="restoreFile = Array.isArray($event) ? $event[0] : $event"
        >
          <template #prepend-inner>
            <FolderOpen :size="20" aria-hidden="true" />
          </template>
        </v-file-input>

        <div class="selected-file" aria-live="polite">
          <strong>{{ restoreFile ? restoreFile.name : 'No file selected' }}</strong>
          <span v-if="restoreFile">{{ Math.ceil(restoreFile.size / 1024) }} KB</span>
        </div>

        <v-btn color="primary" variant="flat" type="submit" :loading="restoring" :disabled="!restoreFile || restoring || backupLoading" block>
          <template #prepend>
            <Upload :size="17" />
          </template>
          Restore Backup
        </v-btn>
      </form>

      <v-alert v-if="backupError" title="Backup failed" :text="backupError" type="error" role="alert" />
      <v-alert v-if="restoreError" title="Restore failed" :text="restoreError" type="error" role="alert" />
      </v-card-text>
    </v-card>

    <p class="setup-footer-note">All settings are stored locally on the P4.</p>
  </div>
</template>

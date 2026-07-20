<script setup>
import { computed, ref, watch } from 'vue'
import { ArrowRight, Download, RefreshCw, Save, Upload } from '@lucide/vue'
import PageHeader from '../components/ui/PageHeader.vue'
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
  saveMessage: {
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
  backupMessage: {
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
  restoreMessage: {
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

const setupRequired = computed(() => props.config?.setupRequired === true)
const haConfig = computed(() => props.config?.config?.ha ?? {})
const haConfigured = computed(() => Boolean(haConfig.value.tokenConfigured))
const haCaConfigured = computed(() => Boolean(haConfig.value.caCertConfigured))
const haCaLabel = computed(() => (haCaConfigured.value ? `${haConfig.value.caCertBytes ?? 0} bytes` : 'not configured'))
const haConnected = computed(() => props.health?.ha === 'connected')
const haTestPassed = computed(() => props.haConnectResult?.connected === true)
const haStepStatus = computed(() => {
  if (haConnected.value) {
    return { label: 'connected', tone: 'success' }
  }
  if (haTestPassed.value) {
    return { label: 'tested', tone: 'success' }
  }
  if (haConfigured.value) {
    return { label: 'configured', tone: 'neutral' }
  }
  return { label: 'attention', tone: 'warning' }
})
const haStepValue = computed(() => {
  if (haConnected.value) {
    return 'Connected'
  }
  if (haTestPassed.value) {
    return 'Reachable'
  }
  return haConfigured.value ? 'Configured' : 'Missing'
})
const haStepDetail = computed(() => {
  if (haConnected.value) {
    return 'Home Assistant runtime is connected.'
  }
  if (haTestPassed.value) {
    return props.haConnectResult?.message || 'Home Assistant API test passed.'
  }
  if (haConfigured.value) {
    return 'Credentials are stored; run the connection test to verify access.'
  }
  return 'Home Assistant URL and token are required.'
})
const haTestTone = computed(() => (props.haConnectResult?.connected ? 'success' : 'warning'))
const haTestLabel = computed(() => {
  if (!props.haConnectResult) {
    return 'not tested'
  }
  return props.haConnectResult.connected ? 'connected' : 'failed'
})
const mappings = computed(() => props.config?.config?.mappings ?? [])
const h2Ready = computed(() => Boolean(props.h2Status?.reachable))
const h2Zigbee = computed(() => props.h2Status?.zigbee ?? {})
const h2RestartPending = computed(() => Boolean(props.h2Link?.requiresRestart))
const zigbeeReady = computed(() => Boolean(h2Zigbee.value.joined))
const zigbeeStatusLabel = computed(() => {
  if (h2Ready.value) {
    if (h2Zigbee.value.joined) {
      return 'connected'
    }
    if (h2Zigbee.value.pairingActive || h2Zigbee.value.pairingRequested) {
      return 'pairing'
    }
    if (h2Zigbee.value.restartRequired) {
      return 'restart required'
    }
    if (h2Zigbee.value.waitingForConfig) {
      return 'waiting for mapping'
    }
    if (h2Zigbee.value.started) {
      return 'ready to pair'
    }
    return 'not started'
  }
  return props.health?.zigbeeLink ?? 'unknown'
})

const steps = computed(() => [
  {
    label: 'Bridge profile',
    value: props.config?.config?.deviceName || 'Zigbee Mirror',
    detail: 'Local device identity is stored on the P4.',
    tone: 'success',
    target: '',
  },
  {
    label: 'Home Assistant',
    value: haStepValue.value,
    detail: haStepDetail.value,
    statusLabel: haStepStatus.value.label,
    tone: haStepStatus.value.tone,
    target: 'setup',
  },
  {
    label: 'H2 link',
    value: h2Ready.value ? 'Online' : h2RestartPending.value ? 'Restart pending' : 'Offline',
    detail: h2Ready.value ? props.h2Status?.firmware?.version ?? 'H2 runtime answered.' : props.h2Status?.message ?? props.h2Link?.transport ?? 'No H2 state.',
    statusLabel: h2Ready.value ? 'ready' : 'attention',
    tone: h2Ready.value ? 'success' : 'warning',
    target: 'connections',
  },
  {
    label: 'Mappings',
    value: String(mappings.value.length),
    detail: mappings.value.length > 0 ? 'Endpoint plan has stored mappings.' : 'No entities are mirrored yet.',
    statusLabel: mappings.value.length > 0 ? 'ready' : 'attention',
    tone: mappings.value.length > 0 ? 'success' : 'warning',
    target: 'mappings',
  },
  {
    label: 'Zigbee',
    value: zigbeeStatusLabel.value,
    detail: zigbeeReady.value ? 'Zigbee network is connected.' : 'Pairing or radio setup is not complete.',
    statusLabel: zigbeeReady.value ? 'ready' : 'attention',
    tone: zigbeeReady.value ? 'success' : 'warning',
    target: 'connections',
  },
])

watch(
  () => props.config,
  (config) => {
    deviceName.value = config?.config?.deviceName || 'Zigbee Mirror'
    haUrl.value = config?.config?.ha?.url || ''
    haConnectAddress.value = config?.config?.ha?.connectAddress || ''
    haToken.value = ''
    haTlsMode.value = config?.config?.ha?.tlsMode || 'system'
    haWebSocketTlsMode.value = config?.config?.ha?.webSocketTlsMode || 'inherit'
    haCaCertPem.value = ''
    haSkipCertCommonNameCheck.value = Boolean(config?.config?.ha?.skipCertCommonNameCheck)
  },
  { immediate: true },
)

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

    <div class="setup-timeline">
      <article v-for="step in steps" :key="step.label" class="setup-step">
        <div>
          <v-chip size="small" :color="toneColor(step.tone)">
            {{ step.statusLabel || (step.tone === 'success' ? 'ready' : 'attention') }}
          </v-chip>
          <span>{{ step.label }}</span>
          <strong>{{ step.value }}</strong>
          <p>{{ step.detail }}</p>
        </div>
        <v-btn v-if="step.target && step.tone !== 'success'" variant="outlined" size="small" @click="$emit('navigate', step.target)">
          <template #prepend>
            <ArrowRight :size="16" />
          </template>
          Open
        </v-btn>
      </article>
    </div>

    <v-card class="panel-card" variant="flat">
      <v-card-item>
        <v-card-title>Home Assistant</v-card-title>
      </v-card-item>
      <v-card-text>
      <form class="firmware-form" @submit.prevent="saveConfiguration">
        <fieldset class="form-section">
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

        <fieldset class="form-section">
          <legend>Advanced connection</legend>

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
            hide-details
          />

          <v-checkbox
            v-if="haTlsMode !== 'insecure' || (haWebSocketTlsMode !== 'inherit' && haWebSocketTlsMode !== 'insecure')"
            v-model="haSkipCertCommonNameCheck"
            label="Skip hostname check"
            :disabled="saving"
            hide-details
          />

          <v-alert v-if="haTlsMode === 'insecure'" text="Certificate verification is disabled." type="warning" />
          <v-alert v-if="haWebSocketTlsMode === 'insecure'" text="WebSocket certificate verification is disabled." type="warning" />
        </fieldset>

        <v-btn color="primary" variant="flat" type="submit" :loading="saving" :disabled="saving" block>
          <template #prepend>
            <Save :size="17" />
          </template>
          Save Configuration
        </v-btn>

        <v-alert v-if="saveMessage" :text="saveMessage" type="success" role="status" />
        <v-alert v-if="saveError" title="Configuration save failed" :text="saveError" type="error" role="alert" />
      </form>
      </v-card-text>
    </v-card>

    <v-card class="panel-card" variant="flat">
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

      <div class="detail-grid">
        <div>
          <span>URL</span>
          <strong>{{ config?.config?.ha?.url || 'not configured' }}</strong>
        </div>
        <div>
          <span>Connect address</span>
          <strong>{{ config?.config?.ha?.connectAddress || 'not configured' }}</strong>
        </div>
        <div>
          <span>Token</span>
          <strong>{{ haConfigured ? 'configured' : 'missing' }}</strong>
        </div>
        <div>
          <span>TLS</span>
          <strong>{{ haConfig.tlsMode || 'system' }}</strong>
        </div>
        <div>
          <span>WebSocket TLS</span>
          <strong>{{ haConfig.webSocketTlsMode || 'inherit' }}</strong>
        </div>
        <div>
          <span>CA certificate</span>
          <strong>{{ haCaLabel }}</strong>
        </div>
        <div>
          <span>Runtime</span>
          <strong>{{ health?.ha ?? 'unknown' }}</strong>
        </div>
        <div>
          <span>Connection test</span>
          <strong>{{ haTestLabel }}</strong>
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

    <v-card class="panel-card" variant="flat">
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
        <v-file-input label="Backup file" accept="application/json,.json" :disabled="restoring" hide-details @update:model-value="restoreFile = Array.isArray($event) ? $event[0] : $event" />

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

      <v-alert v-if="backupMessage" :text="backupMessage" type="success" role="status" />
      <v-alert v-if="restoreMessage" :text="restoreMessage" type="success" role="status" />
      <v-alert v-if="backupError" title="Backup failed" :text="backupError" type="error" role="alert" />
      <v-alert v-if="restoreError" title="Restore failed" :text="restoreError" type="error" role="alert" />
      </v-card-text>
    </v-card>
  </div>
</template>

<script setup>
import { computed, ref, watch } from 'vue'
import { RefreshCw, RotateCcw, Save, Undo2 } from '@lucide/vue'
import PageHeader from '../components/ui/PageHeader.vue'
import { useUnsavedChanges } from '../composables/useUnsavedChanges'
import { toneColor } from '../utils/vuetifyTone'

const props = defineProps({
  networkConfig: {
    type: Object,
    default: null,
  },
  networkStatus: {
    type: Object,
    default: null,
  },
  loading: {
    type: Boolean,
    default: false,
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
  restartError: {
    type: String,
    default: '',
  },
  networkConfigError: {
    type: String,
    default: '',
  },
  networkStatusError: {
    type: String,
    default: '',
  },
})

const emit = defineEmits({
  save: (payload) => typeof payload === 'object' && payload !== null,
  restart: null,
  refresh: null,
})

const mode = ref('dhcp')
const hostname = ref('')
const ipv4Address = ref('')
const ipv4Netmask = ref('')
const ipv4Gateway = ref('')
const dnsMain = ref('')
const dnsBackup = ref('')
const dnsFallback = ref('')

const modeOptions = [
  { id: 'dhcp', label: 'DHCP', detail: 'Automatic IPv4 lease' },
  { id: 'static', label: 'Static IPv4', detail: 'Fixed address' },
]

const storedConfig = computed(() => props.networkConfig ?? {})
const restartRequired = computed(() => Boolean(props.networkConfig?.restartRequired))
const linkUp = computed(() => props.networkStatus?.ethernet?.linkUp)
const linkLabel = computed(() => (linkUp.value === true ? 'link up' : linkUp.value === false ? 'link down' : 'unknown'))
const linkTone = computed(() => (linkUp.value === true ? 'success' : 'warning'))
const modeLabel = computed(() => (storedConfig.value.mode === 'static' ? 'static IPv4' : 'DHCP'))
const statusModeTone = computed(() => (restartRequired.value ? 'warning' : 'neutral'))

watch(
  () => props.networkConfig,
  resetNetworkState,
  { immediate: true },
)

function resetNetworkState(value = props.networkConfig) {
  const config = value ?? {}
  const ipv4 = config.ipv4 ?? {}
  const dns = config.dns ?? {}
  mode.value = config.mode === 'static' ? 'static' : 'dhcp'
  hostname.value = config.hostname ?? ''
  ipv4Address.value = ipv4.address ?? ''
  ipv4Netmask.value = ipv4.netmask ?? ''
  ipv4Gateway.value = ipv4.gateway ?? ''
  dnsMain.value = dns.main ?? ''
  dnsBackup.value = dns.backup ?? ''
  dnsFallback.value = dns.fallback ?? ''
}

function normalize(value) {
  return value.trim()
}

function payloadFromState() {
  return {
    mode: mode.value,
    hostname: normalize(hostname.value),
    ipv4: {
      address: normalize(ipv4Address.value),
      netmask: normalize(ipv4Netmask.value),
      gateway: normalize(ipv4Gateway.value),
    },
    dns: {
      main: normalize(dnsMain.value),
      backup: normalize(dnsBackup.value),
      fallback: normalize(dnsFallback.value),
    },
  }
}

function comparableConfig(value) {
  const config = value?.config ?? value ?? {}
  return JSON.stringify({
    mode: config.mode === 'static' ? 'static' : 'dhcp',
    hostname: config.hostname ?? '',
    ipv4: {
      address: config.ipv4?.address ?? '',
      netmask: config.ipv4?.netmask ?? '',
      gateway: config.ipv4?.gateway ?? '',
    },
    dns: {
      main: config.dns?.main ?? '',
      backup: config.dns?.backup ?? '',
      fallback: config.dns?.fallback ?? '',
    },
  })
}

function isValidIpv4(value) {
  if (value === '0.0.0.0') {
    return false
  }
  const parts = value.split('.')
  return parts.length === 4 && parts.every((part) => {
    if (!/^\d{1,3}$/.test(part)) {
      return false
    }
    const number = Number(part)
    return number >= 0 && number <= 255
  })
}

function optionalIpv4Error(value, label) {
  const normalized = normalize(value)
  return normalized && !isValidIpv4(normalized) ? `${label} must be a valid IPv4 address.` : ''
}

const localValidation = computed(() => {
  const normalizedHostname = normalize(hostname.value)
  if (normalizedHostname && !/^[A-Za-z0-9](?:[A-Za-z0-9-]{0,30}[A-Za-z0-9])?$/.test(normalizedHostname)) {
    return 'Hostname must be 32 characters or less and contain only letters, digits, or hyphen.'
  }

  if (mode.value === 'static') {
    if (!normalize(ipv4Address.value) || !normalize(ipv4Netmask.value) || !normalize(ipv4Gateway.value)) {
      return 'Static IPv4 requires address, netmask, and gateway.'
    }
    for (const [value, label] of [
      [ipv4Address.value, 'IPv4 address'],
      [ipv4Netmask.value, 'Netmask'],
      [ipv4Gateway.value, 'Gateway'],
    ]) {
      if (!isValidIpv4(normalize(value))) {
        return `${label} must be a valid IPv4 address.`
      }
    }
  }

  return optionalIpv4Error(dnsMain.value, 'DNS main') ||
    optionalIpv4Error(dnsBackup.value, 'DNS backup') ||
    optionalIpv4Error(dnsFallback.value, 'DNS fallback')
})

const dirty = computed(() => comparableConfig(payloadFromState()) !== comparableConfig(storedConfig.value))
const { discardChanges } = useUnsavedChanges({
  id: 'network',
  label: 'Network',
  isDirty: dirty,
  onDiscard: resetNetworkState,
})

function saveNetworkConfig() {
  if (localValidation.value) {
    return
  }
  emit('save', payloadFromState())
}

function displayValue(value) {
  return value || 'not reported'
}
</script>

<template>
  <div class="page-stack">
    <PageHeader title="Network" subtitle="Ethernet address and resolver settings">
      <template #actions>
        <v-btn variant="outlined" size="small" :disabled="loading" :loading="loading" @click="$emit('refresh')">
          <template #prepend>
            <RefreshCw :size="16" :class="{ 'is-spinning': loading }" />
          </template>
          Refresh
        </v-btn>
      </template>
    </PageHeader>

    <v-row dense align="start">
      <v-col cols="12" md="6">
      <v-card class="panel-card">
        <v-card-item>
          <v-card-title>Runtime</v-card-title>
        </v-card-item>
        <v-card-text>
        <div class="mode-status-row">
          <v-chip size="small" :color="toneColor(linkTone)">{{ linkLabel }}</v-chip>
          <v-chip size="small" :color="toneColor(statusModeTone)">{{ modeLabel }}</v-chip>
          <v-chip v-if="restartRequired" size="small" color="warning">restart required</v-chip>
        </div>
        <div class="detail-grid">
          <div>
            <span>Hostname</span>
            <strong>{{ displayValue(networkStatus?.interface?.hostname) }}</strong>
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
        <v-alert v-if="networkStatusError" title="Network status failed" :text="networkStatusError" type="error" role="alert" />
        </v-card-text>
      </v-card>
      </v-col>

      <v-col cols="12" md="6">
      <v-card class="panel-card">
        <v-card-item>
          <v-card-title>Settings</v-card-title>
        </v-card-item>
        <v-card-text>
        <form class="firmware-form" @submit.prevent="saveNetworkConfig">
          <v-text-field
            v-model="hostname"
            label="Hostname"
            maxlength="32"
            placeholder="zigbee-mirror"
            :disabled="saving"
            hide-details
          />

          <v-btn-toggle v-model="mode" class="mode-options" mandatory divided aria-label="IPv4 mode">
            <v-btn
              v-for="option in modeOptions"
              :key="option.id"
              class="mode-option"
              :value="option.id"
              :disabled="saving"
              :aria-pressed="mode === option.id ? 'true' : 'false'"
            >
              <strong>{{ option.label }}</strong>
              <span>{{ option.detail }}</span>
            </v-btn>
          </v-btn-toggle>

          <v-row v-if="mode === 'static'" dense>
            <v-col cols="12" sm="4">
              <v-text-field v-model="ipv4Address" label="IPv4 address" inputmode="numeric" maxlength="15" placeholder="192.168.1.42" :disabled="saving" hide-details />
            </v-col>
            <v-col cols="12" sm="4">
              <v-text-field v-model="ipv4Netmask" label="Netmask" inputmode="numeric" maxlength="15" placeholder="255.255.255.0" :disabled="saving" hide-details />
            </v-col>
            <v-col cols="12" sm="4">
              <v-text-field v-model="ipv4Gateway" label="Gateway" inputmode="numeric" maxlength="15" placeholder="192.168.1.1" :disabled="saving" hide-details />
            </v-col>
          </v-row>

          <v-row dense>
            <v-col cols="12" sm="4">
              <v-text-field v-model="dnsMain" label="DNS main" inputmode="numeric" maxlength="15" placeholder="192.168.1.1" :disabled="saving" hide-details />
            </v-col>
            <v-col cols="12" sm="4">
              <v-text-field v-model="dnsBackup" label="DNS backup" inputmode="numeric" maxlength="15" placeholder="1.1.1.1" :disabled="saving" hide-details />
            </v-col>
            <v-col cols="12" sm="4">
              <v-text-field v-model="dnsFallback" label="DNS fallback" inputmode="numeric" maxlength="15" placeholder="8.8.8.8" :disabled="saving" hide-details />
            </v-col>
          </v-row>

          <v-alert v-if="restartRequired" text="Restart P4 to apply saved network settings." type="warning" />
          <v-alert v-if="localValidation" :text="localValidation" type="warning" />
          <v-alert v-if="networkConfigError" title="Network configuration failed" :text="networkConfigError" type="error" role="alert" />
          <v-alert v-if="saveError" title="Network save failed" :text="saveError" type="error" role="alert" />
          <v-alert v-if="restartError" title="P4 restart failed" :text="restartError" type="error" role="alert" />

          <div class="button-row">
            <v-btn color="primary" variant="flat" type="submit" :disabled="saving || !dirty || Boolean(localValidation)" :loading="saving">
              <template #prepend>
                <Save :size="17" />
              </template>
              Save
            </v-btn>
            <v-btn variant="text" :disabled="saving || !dirty" @click="discardChanges">
              <template #prepend>
                <Undo2 :size="17" />
              </template>
              Discard
            </v-btn>
            <v-btn variant="outlined" :disabled="restarting || !restartRequired" :loading="restarting" @click="$emit('restart')">
              <template #prepend>
                <RotateCcw :size="17" />
              </template>
              Restart P4
            </v-btn>
          </div>
        </form>
        </v-card-text>
      </v-card>
      </v-col>
    </v-row>
  </div>
</template>

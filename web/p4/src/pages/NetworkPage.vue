<script setup>
import { computed, ref, watch } from 'vue'
import { RefreshCw, RotateCcw, Save } from '@lucide/vue'
import BaseButton from '../components/ui/BaseButton.vue'
import BaseCard from '../components/ui/BaseCard.vue'
import ErrorState from '../components/ui/ErrorState.vue'
import PageHeader from '../components/ui/PageHeader.vue'
import StatusBadge from '../components/ui/StatusBadge.vue'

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

const storedConfig = computed(() => props.networkConfig?.config ?? {})
const restartRequired = computed(() => Boolean(props.networkConfig?.restartRequired))
const linkUp = computed(() => props.networkStatus?.ethernet?.linkUp)
const linkLabel = computed(() => (linkUp.value === true ? 'link up' : linkUp.value === false ? 'link down' : 'unknown'))
const linkTone = computed(() => (linkUp.value === true ? 'success' : 'warning'))
const modeLabel = computed(() => (storedConfig.value.mode === 'static' ? 'static IPv4' : 'DHCP'))
const statusModeTone = computed(() => (restartRequired.value ? 'warning' : 'neutral'))

watch(
  () => props.networkConfig,
  (value) => {
    const config = value?.config ?? {}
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
  },
  { immediate: true },
)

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

function selectMode(nextMode) {
  mode.value = nextMode
}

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
        <BaseButton variant="secondary" size="sm" :disabled="loading" :loading="loading" @click="$emit('refresh')">
          <template #icon>
            <RefreshCw :size="16" :class="{ 'is-spinning': loading }" />
          </template>
          Refresh
        </BaseButton>
      </template>
    </PageHeader>

    <div class="content-grid">
      <BaseCard title="Runtime">
        <div class="mode-status-row">
          <StatusBadge :label="linkLabel" :tone="linkTone" />
          <StatusBadge :label="modeLabel" :tone="statusModeTone" />
          <StatusBadge v-if="restartRequired" label="restart required" tone="warning" />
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
        <ErrorState v-if="networkStatusError" title="Network status failed" :message="networkStatusError" />
      </BaseCard>

      <BaseCard title="Settings">
        <form class="firmware-form" @submit.prevent="saveNetworkConfig">
          <label class="form-field">
            <span>Hostname</span>
            <input v-model="hostname" type="text" maxlength="32" placeholder="zigbee-mirror" :disabled="saving" />
          </label>

          <div class="mode-options" role="radiogroup" aria-label="IPv4 mode">
            <button
              v-for="option in modeOptions"
              :key="option.id"
              type="button"
              class="mode-option"
              :class="{ 'is-selected': mode === option.id }"
              :aria-checked="mode === option.id"
              role="radio"
              :disabled="saving"
              @click="selectMode(option.id)"
            >
              <strong>{{ option.label }}</strong>
              <span>{{ option.detail }}</span>
            </button>
          </div>

          <div v-if="mode === 'static'" class="form-grid">
            <label class="form-field">
              <span>IPv4 address</span>
              <input v-model="ipv4Address" type="text" inputmode="numeric" maxlength="15" placeholder="192.168.1.42" :disabled="saving" />
            </label>
            <label class="form-field">
              <span>Netmask</span>
              <input v-model="ipv4Netmask" type="text" inputmode="numeric" maxlength="15" placeholder="255.255.255.0" :disabled="saving" />
            </label>
            <label class="form-field">
              <span>Gateway</span>
              <input v-model="ipv4Gateway" type="text" inputmode="numeric" maxlength="15" placeholder="192.168.1.1" :disabled="saving" />
            </label>
          </div>

          <div class="form-grid">
            <label class="form-field">
              <span>DNS main</span>
              <input v-model="dnsMain" type="text" inputmode="numeric" maxlength="15" placeholder="192.168.1.1" :disabled="saving" />
            </label>
            <label class="form-field">
              <span>DNS backup</span>
              <input v-model="dnsBackup" type="text" inputmode="numeric" maxlength="15" placeholder="1.1.1.1" :disabled="saving" />
            </label>
            <label class="form-field">
              <span>DNS fallback</span>
              <input v-model="dnsFallback" type="text" inputmode="numeric" maxlength="15" placeholder="8.8.8.8" :disabled="saving" />
            </label>
          </div>

          <p v-if="restartRequired" class="notice notice--warning">Restart P4 to apply saved network settings.</p>
          <p v-if="localValidation" class="notice notice--warning">{{ localValidation }}</p>
          <p v-if="saveMessage" class="notice notice--success" role="status">{{ saveMessage }}</p>
          <p v-if="restartMessage" class="notice notice--success" role="status">{{ restartMessage }}</p>
          <ErrorState v-if="networkConfigError" title="Network configuration failed" :message="networkConfigError" />
          <ErrorState v-if="saveError" title="Network save failed" :message="saveError" />
          <ErrorState v-if="restartError" title="P4 restart failed" :message="restartError" />

          <div class="button-row">
            <BaseButton variant="primary" type="submit" :disabled="saving || !dirty || Boolean(localValidation)" :loading="saving">
              <template #icon>
                <Save :size="17" />
              </template>
              Save
            </BaseButton>
            <BaseButton variant="secondary" :disabled="restarting || !restartRequired" :loading="restarting" @click="$emit('restart')">
              <template #icon>
                <RotateCcw :size="17" />
              </template>
              Restart P4
            </BaseButton>
          </div>
        </form>
      </BaseCard>
    </div>
  </div>
</template>

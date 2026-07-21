<script setup>
import { computed, ref, watch } from 'vue'
import { useI18n } from 'vue-i18n'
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

const { t } = useI18n({ useScope: 'global' })
const mode = ref('dhcp')
const hostname = ref('')
const ipv4Address = ref('')
const ipv4Netmask = ref('')
const ipv4Gateway = ref('')
const dnsMain = ref('')
const dnsBackup = ref('')
const dnsFallback = ref('')
const advancedPanel = ref(null)
const restartDialogOpen = ref(false)
const restartPromptPending = ref(false)
const baselineConfig = ref('')

const storedConfig = computed(() => props.networkConfig ?? {})
const restartRequired = computed(() => Boolean(props.networkConfig?.restartRequired))
const formDisabled = computed(() => props.saving || (props.loading && !props.networkConfig))
const statusRoot = computed(() => props.networkStatus ?? {})
const statusIpv4 = computed(() => (typeof statusRoot.value.ipv4 === 'object' ? statusRoot.value.ipv4 : {}))
const statusDns = computed(() => statusRoot.value.dns ?? {})
const linkUp = computed(() => statusRoot.value.ethernet?.linkUp ?? statusRoot.value.linkUp)
const linkLabel = computed(() => {
  if (linkUp.value === true) return t('network.values.linkUp')
  if (linkUp.value === false) return t('network.values.linkDown')
  return t('network.values.unknown')
})
const linkTone = computed(() => (linkUp.value === true ? 'success' : 'warning'))
const modeLabel = computed(() => (
  storedConfig.value.mode === 'static' ? t('network.values.staticIpv4') : t('network.values.dhcp')
))
const runtimeIpv4Address = computed(() => (
  typeof statusRoot.value.ipv4 === 'string' ? statusRoot.value.ipv4 : statusIpv4.value.address
))
const runtimeHostname = computed(() => statusRoot.value.interface?.hostname ?? statusRoot.value.hostname)
const runtimeGateway = computed(() => statusIpv4.value.gateway)
const runtimeMac = computed(() => statusRoot.value.ethernet?.mac ?? statusRoot.value.mac)
const staticIpv4Enabled = computed({
  get: () => mode.value === 'static',
  set: (enabled) => {
    mode.value = enabled ? 'static' : 'dhcp'
  },
})

watch(
  () => props.saving,
  (saving, wasSaving) => {
    if (!wasSaving || saving) return
    if (!props.saveError) resetNetworkState(props.networkConfig)
    if (!restartPromptPending.value) return
    restartPromptPending.value = false
    if (!props.saveError && restartRequired.value) restartDialogOpen.value = true
  },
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
  advancedPanel.value = mode.value === 'static' || dnsMain.value || dnsBackup.value || dnsFallback.value ? 'advanced' : null
  baselineConfig.value = comparableConfig(config)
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
  if (value === '0.0.0.0') return false
  const parts = value.split('.')
  return parts.length === 4 && parts.every((part) => {
    if (!/^\d{1,3}$/.test(part)) return false
    const number = Number(part)
    return number >= 0 && number <= 255
  })
}

function ipv4Error(value, labelKey, required = false) {
  const normalized = normalize(value)
  if (!normalized) return required ? t('network.validation.required', { field: t(labelKey) }) : ''
  return isValidIpv4(normalized) ? '' : t('network.validation.ipv4', { field: t(labelKey) })
}

const hostnameError = computed(() => {
  const value = normalize(hostname.value)
  return value && !/^[A-Za-z0-9](?:[A-Za-z0-9-]{0,30}[A-Za-z0-9])?$/.test(value)
    ? t('network.validation.hostname')
    : ''
})
const ipv4AddressError = computed(() => mode.value === 'static' ? ipv4Error(ipv4Address.value, 'network.fields.ipv4Address', true) : '')
const ipv4NetmaskError = computed(() => mode.value === 'static' ? ipv4Error(ipv4Netmask.value, 'network.fields.netmask', true) : '')
const ipv4GatewayError = computed(() => mode.value === 'static' ? ipv4Error(ipv4Gateway.value, 'network.fields.gateway', true) : '')
const dnsMainError = computed(() => ipv4Error(dnsMain.value, 'network.fields.dnsMain'))
const dnsBackupError = computed(() => ipv4Error(dnsBackup.value, 'network.fields.dnsBackup'))
const dnsFallbackError = computed(() => ipv4Error(dnsFallback.value, 'network.fields.dnsFallback'))
const localValidation = computed(() => (
  hostnameError.value ||
  ipv4AddressError.value ||
  ipv4NetmaskError.value ||
  ipv4GatewayError.value ||
  dnsMainError.value ||
  dnsBackupError.value ||
  dnsFallbackError.value
))
const dirty = computed(() => comparableConfig(payloadFromState()) !== baselineConfig.value)

const { discardChanges } = useUnsavedChanges({
  id: 'network',
  label: 'Network',
  isDirty: dirty,
  onDiscard: resetNetworkState,
})

let sourceInitialized = false
watch(
  () => props.networkConfig,
  (value) => {
    const incomingConfig = comparableConfig(value ?? {})
    if (!sourceInitialized || (!dirty.value && incomingConfig !== baselineConfig.value)) {
      resetNetworkState(value)
    }
    sourceInitialized = true
  },
  { immediate: true },
)

watch(dirty, (isDirty, wasDirty) => {
  if (wasDirty && !isDirty && comparableConfig(storedConfig.value) !== baselineConfig.value) {
    resetNetworkState(props.networkConfig)
  }
})

function saveNetworkConfig() {
  if (localValidation.value) return
  restartPromptPending.value = true
  emit('save', payloadFromState())
}

function openRestartDialog() {
  restartDialogOpen.value = true
}

function restartNow() {
  restartDialogOpen.value = false
  emit('restart')
}

function displayValue(value) {
  return value || t('network.values.notReported')
}
</script>

<template>
  <div class="d-flex flex-column ga-6">
    <PageHeader :title="t('network.title')" :subtitle="t('network.subtitle')">
      <template #actions>
        <v-btn variant="outlined" size="small" :disabled="loading" :loading="loading" @click="$emit('refresh')">
          <template #prepend><RefreshCw :size="16" :class="{ 'is-spinning': loading }" /></template>
          {{ t('network.actions.refresh') }}
        </v-btn>
      </template>
    </PageHeader>

    <v-row align="start">
      <v-col cols="12" lg="4">
        <v-card>
          <v-card-item><v-card-title>{{ t('network.status.title') }}</v-card-title></v-card-item>
          <v-skeleton-loader v-if="loading && !networkStatus" type="list-item-two-line@4" />
          <template v-else>
            <v-list lines="two" density="comfortable">
              <v-list-item :title="t('network.status.ethernet')" :subtitle="displayValue(runtimeMac)">
                <template #append><v-chip size="small" :color="toneColor(linkTone)" variant="tonal">{{ linkLabel }}</v-chip></template>
              </v-list-item>
              <v-list-item :title="displayValue(runtimeIpv4Address)" :subtitle="modeLabel" />
              <v-list-item :title="displayValue(runtimeHostname)" :subtitle="t('network.fields.hostname')" />
              <v-list-item :title="displayValue(runtimeGateway)" :subtitle="t('network.fields.gateway')" />
            </v-list>
            <div class="pa-4 pt-0">
              <v-alert v-if="restartRequired" type="warning" variant="tonal" :text="t('network.status.restartPending')">
                <template #append>
                  <v-btn variant="text" :disabled="restarting" :loading="restarting" @click="openRestartDialog">
                    {{ t('network.actions.restartNow') }}
                  </v-btn>
                </template>
              </v-alert>
              <v-alert v-if="networkStatusError" class="mt-4" :title="t('network.errors.status')" :text="networkStatusError" type="error" variant="tonal" role="alert" />
              <v-alert v-if="restartError" class="mt-4" :title="t('network.errors.restart')" :text="restartError" type="error" variant="tonal" role="alert" />
            </div>
          </template>
        </v-card>
      </v-col>

      <v-col cols="12" lg="8">
        <v-card>
          <v-card-item>
            <v-card-title>{{ t('network.settings.title') }}</v-card-title>
            <v-card-subtitle>{{ t('network.settings.subtitle') }}</v-card-subtitle>
          </v-card-item>
          <v-card-text>
            <v-form class="d-flex flex-column ga-4" @submit.prevent="saveNetworkConfig">
              <v-text-field
                v-model="hostname"
                :label="t('network.fields.hostname')"
                :hint="t('network.hints.hostname')"
                :error-messages="hostnameError"
                maxlength="32"
                placeholder="zigbee-mirror"
                :disabled="formDisabled"
                persistent-hint
              />

              <v-alert type="info" variant="tonal" :text="t('network.settings.dhcpPrimary')" />

              <v-expansion-panels v-model="advancedPanel" variant="accordion">
                <v-expansion-panel value="advanced">
                  <v-expansion-panel-title>{{ t('network.advanced.title') }}</v-expansion-panel-title>
                  <v-expansion-panel-text>
                    <v-switch
                      v-model="staticIpv4Enabled"
                      color="primary"
                      :label="t('network.fields.useStaticIpv4')"
                      :hint="t('network.hints.staticIpv4')"
                      :disabled="formDisabled"
                      persistent-hint
                    />

                    <v-row v-if="staticIpv4Enabled" class="mt-1">
                      <v-col cols="12" md="4">
                        <v-text-field v-model="ipv4Address" :label="t('network.fields.ipv4Address')" :error-messages="ipv4AddressError" inputmode="numeric" maxlength="15" placeholder="192.168.1.42" :disabled="formDisabled" />
                      </v-col>
                      <v-col cols="12" md="4">
                        <v-text-field v-model="ipv4Netmask" :label="t('network.fields.netmask')" :error-messages="ipv4NetmaskError" inputmode="numeric" maxlength="15" placeholder="255.255.255.0" :disabled="formDisabled" />
                      </v-col>
                      <v-col cols="12" md="4">
                        <v-text-field v-model="ipv4Gateway" :label="t('network.fields.gateway')" :error-messages="ipv4GatewayError" inputmode="numeric" maxlength="15" placeholder="192.168.1.1" :disabled="formDisabled" />
                      </v-col>
                    </v-row>

                    <v-divider class="my-5" />
                    <h3 class="text-subtitle-1 font-weight-medium mb-1">{{ t('network.advanced.dnsTitle') }}</h3>
                    <p class="text-body-2 text-medium-emphasis mb-4">{{ t('network.hints.dns') }}</p>
                    <v-row>
                      <v-col cols="12" md="4">
                        <v-text-field v-model="dnsMain" :label="t('network.fields.dnsMain')" :error-messages="dnsMainError" inputmode="numeric" maxlength="15" placeholder="192.168.1.1" :disabled="formDisabled" />
                      </v-col>
                      <v-col cols="12" md="4">
                        <v-text-field v-model="dnsBackup" :label="t('network.fields.dnsBackup')" :error-messages="dnsBackupError" inputmode="numeric" maxlength="15" placeholder="1.1.1.1" :disabled="formDisabled" />
                      </v-col>
                      <v-col cols="12" md="4">
                        <v-text-field v-model="dnsFallback" :label="t('network.fields.dnsFallback')" :error-messages="dnsFallbackError" inputmode="numeric" maxlength="15" placeholder="8.8.8.8" :disabled="formDisabled" />
                      </v-col>
                    </v-row>
                  </v-expansion-panel-text>
                </v-expansion-panel>
              </v-expansion-panels>

              <v-alert v-if="networkConfigError" :title="t('network.errors.configuration')" :text="networkConfigError" type="error" variant="tonal" role="alert" />
              <v-alert v-if="saveError" :title="t('network.errors.save')" :text="saveError" type="error" variant="tonal" role="alert" />

              <div class="d-flex flex-wrap justify-end ga-2">
                <v-btn variant="text" :disabled="formDisabled || !dirty" @click="discardChanges">
                  <template #prepend><Undo2 :size="17" /></template>
                  {{ t('network.actions.discard') }}
                </v-btn>
                <v-btn color="primary" variant="flat" type="submit" :disabled="formDisabled || !dirty || Boolean(localValidation)" :loading="saving">
                  <template #prepend><Save :size="17" /></template>
                  {{ t('network.actions.save') }}
                </v-btn>
              </div>
            </v-form>
          </v-card-text>
        </v-card>
      </v-col>
    </v-row>

    <v-dialog v-model="restartDialogOpen" max-width="540" aria-labelledby="network-restart-dialog-title">
      <v-card>
        <v-card-title id="network-restart-dialog-title">{{ t('network.restartDialog.title') }}</v-card-title>
        <v-card-text>{{ t('network.restartDialog.text') }}</v-card-text>
        <v-card-actions>
          <v-spacer />
          <v-btn variant="text" @click="restartDialogOpen = false">{{ t('network.actions.later') }}</v-btn>
          <v-btn color="primary" variant="flat" :loading="restarting" :disabled="restarting" @click="restartNow">
            <template #prepend><RotateCcw :size="17" /></template>
            {{ t('network.actions.restartNow') }}
          </v-btn>
        </v-card-actions>
      </v-card>
    </v-dialog>
  </div>
</template>

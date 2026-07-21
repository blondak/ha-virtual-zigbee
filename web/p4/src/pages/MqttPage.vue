<script setup>
import { computed, ref, watch } from 'vue'
import { useI18n } from 'vue-i18n'
import { RefreshCw, Save, Undo2 } from '@lucide/vue'
import PageHeader from '../components/ui/PageHeader.vue'
import { useUnsavedChanges } from '../composables/useUnsavedChanges'
import { toneColor } from '../utils/vuetifyTone'

const props = defineProps({
  mqtt: { type: Object, default: null },
  loading: { type: Boolean, default: false },
  saving: { type: Boolean, default: false },
  loadError: { type: String, default: '' },
  saveError: { type: String, default: '' },
})

const emit = defineEmits({
  save: (payload) => typeof payload === 'object' && payload !== null,
  refresh: null,
})

const { t } = useI18n({ useScope: 'global' })
const enabled = ref(false)
const host = ref('')
const port = ref(1883)
const tls = ref(false)
const username = ref('')
const password = ref('')
const removePassword = ref(false)
const discoveryPrefix = ref('homeassistant')
const baseTopic = ref('')
const heartbeatSeconds = ref(60)
const caCertPem = ref('')
const removeCaCert = ref(false)
const skipHostnameCheck = ref(false)
const advancedPanel = ref(null)
const baselineConfig = ref('')

const storedConfig = computed(() => props.mqtt?.config ?? {})
const status = computed(() => props.mqtt?.status ?? {})
const formDisabled = computed(() => props.saving || (props.loading && !props.mqtt))
const connected = computed(() => status.value.connected === true)
const statusTone = computed(() => {
  if (connected.value) return 'success'
  if (status.value.state === 'error') return 'error'
  if (['connecting', 'waiting_network', 'disconnected', 'restarting', 'disabling'].includes(status.value.state)) return 'warning'
  return 'neutral'
})
const statusLabel = computed(() => t(`mqtt.states.${status.value.state || 'unknown'}`))
const hasAdvancedValues = computed(() => (
  tls.value || discoveryPrefix.value !== 'homeassistant' || baseTopic.value || heartbeatSeconds.value !== 60
))

function resetState(value = props.mqtt) {
  const config = value?.config ?? {}
  enabled.value = Boolean(config.enabled)
  host.value = config.host ?? ''
  port.value = Number(config.port ?? (config.tls ? 8883 : 1883))
  tls.value = Boolean(config.tls)
  username.value = config.username ?? ''
  password.value = ''
  removePassword.value = false
  discoveryPrefix.value = config.discoveryPrefix ?? 'homeassistant'
  baseTopic.value = config.baseTopic ?? ''
  heartbeatSeconds.value = Number(config.heartbeatSeconds ?? 60)
  caCertPem.value = ''
  removeCaCert.value = false
  skipHostnameCheck.value = Boolean(config.skipHostnameCheck)
  advancedPanel.value = hasAdvancedValues.value ? 'advanced' : null
  baselineConfig.value = comparable(config)
}

function normalize(value) {
  return String(value ?? '').trim()
}

function basePayload() {
  return {
    enabled: enabled.value,
    host: normalize(host.value),
    port: Number(port.value),
    tls: tls.value,
    username: normalize(username.value),
    discoveryPrefix: normalize(discoveryPrefix.value),
    baseTopic: normalize(baseTopic.value),
    heartbeatSeconds: Number(heartbeatSeconds.value),
    skipHostnameCheck: skipHostnameCheck.value,
  }
}

function payloadFromState() {
  const payload = basePayload()
  if (removePassword.value) payload.password = null
  else if (password.value) payload.password = password.value
  if (removeCaCert.value) payload.caCertPem = null
  else if (caCertPem.value.trim()) payload.caCertPem = caCertPem.value.trim()
  return payload
}

function comparable(value) {
  const config = value?.config ?? value ?? {}
  return JSON.stringify({
    enabled: Boolean(config.enabled),
    host: config.host ?? '',
    port: Number(config.port ?? 1883),
    tls: Boolean(config.tls),
    username: config.username ?? '',
    discoveryPrefix: config.discoveryPrefix ?? 'homeassistant',
    baseTopic: config.baseTopic ?? '',
    heartbeatSeconds: Number(config.heartbeatSeconds ?? 60),
    skipHostnameCheck: Boolean(config.skipHostnameCheck),
  })
}

const topicPattern = /^[^+#/\u0000-\u001f\u007f](?:[^+#\u0000-\u001f\u007f]*[^+#/\u0000-\u001f\u007f])?$/
const hostError = computed(() => {
  const value = normalize(host.value)
  if (enabled.value && !value) return t('mqtt.validation.hostRequired')
  if (value.includes('://') || /\s/.test(value)) return t('mqtt.validation.host')
  return ''
})
const portError = computed(() => (
  Number.isInteger(Number(port.value)) && Number(port.value) >= 1 && Number(port.value) <= 65535
    ? ''
    : t('mqtt.validation.port')
))
function topicError(value) {
  const normalized = normalize(value)
  return normalized && !topicPattern.test(normalized) ? t('mqtt.validation.topic') : ''
}
const discoveryPrefixError = computed(() => topicError(discoveryPrefix.value) || (!normalize(discoveryPrefix.value) ? t('mqtt.validation.topicRequired') : ''))
const baseTopicError = computed(() => topicError(baseTopic.value))
const heartbeatError = computed(() => (
  Number.isInteger(Number(heartbeatSeconds.value)) && Number(heartbeatSeconds.value) >= 10 && Number(heartbeatSeconds.value) <= 3600
    ? ''
    : t('mqtt.validation.heartbeat')
))
const localValidation = computed(() => (
  hostError.value || portError.value || discoveryPrefixError.value || baseTopicError.value || heartbeatError.value
))
const dirty = computed(() => (
  comparable(basePayload()) !== baselineConfig.value
  || Boolean(password.value)
  || removePassword.value
  || Boolean(caCertPem.value.trim())
  || removeCaCert.value
))

const { discardChanges } = useUnsavedChanges({
  id: 'mqtt',
  label: 'MQTT',
  isDirty: dirty,
  onDiscard: resetState,
})

let sourceInitialized = false
watch(
  () => props.mqtt,
  (value) => {
    const incomingConfig = comparable(value?.config ?? {})
    if (!sourceInitialized || (!dirty.value && incomingConfig !== baselineConfig.value)) {
      resetState(value)
    }
    sourceInitialized = true
  },
  { immediate: true },
)

watch(
  () => props.saving,
  (saving, wasSaving) => {
    if (wasSaving && !saving && !props.saveError) {
      resetState(props.mqtt)
    }
  },
)

watch(dirty, (isDirty, wasDirty) => {
  if (wasDirty && !isDirty && comparable(storedConfig.value) !== baselineConfig.value) {
    resetState(props.mqtt)
  }
})

function save() {
  if (!localValidation.value) emit('save', payloadFromState())
}

function display(value) {
  return value || t('mqtt.values.notReported')
}
</script>

<template>
  <div class="d-flex flex-column ga-6">
    <PageHeader :title="t('mqtt.title')" :subtitle="t('mqtt.subtitle')">
      <template #actions>
        <v-btn variant="outlined" size="small" :loading="loading" :disabled="loading" @click="$emit('refresh')">
          <template #prepend><RefreshCw :size="16" :class="{ 'is-spinning': loading }" /></template>
          {{ t('mqtt.actions.refresh') }}
        </v-btn>
      </template>
    </PageHeader>

    <v-row align="start">
      <v-col cols="12" lg="4">
        <v-card>
          <v-card-item><v-card-title>{{ t('mqtt.status.title') }}</v-card-title></v-card-item>
          <v-skeleton-loader v-if="loading && !mqtt" type="list-item-two-line@4" />
          <template v-else>
            <v-list lines="two" density="comfortable">
              <v-list-item :title="t('mqtt.status.broker')" :subtitle="storedConfig.enabled ? `${display(storedConfig.host)}:${storedConfig.port ?? port}` : t('mqtt.states.disabled')">
                <template #append><v-chip size="small" :color="toneColor(statusTone)" variant="tonal">{{ statusLabel }}</v-chip></template>
              </v-list-item>
              <v-list-item :title="display(status.effectiveBaseTopic)" :subtitle="t('mqtt.fields.baseTopic')" />
              <v-list-item :title="String(status.publishCount ?? 0)" :subtitle="t('mqtt.status.published')" />
              <v-list-item :title="String(status.reconnectCount ?? 0)" :subtitle="t('mqtt.status.connections')" />
            </v-list>
            <div class="pa-4 pt-0">
              <v-alert v-if="status.lastError" type="error" variant="tonal" :title="t('mqtt.errors.runtime')" :text="status.lastError" role="alert" />
              <v-alert v-if="loadError" class="mt-4" type="error" variant="tonal" :title="t('mqtt.errors.load')" :text="loadError" role="alert" />
            </div>
          </template>
        </v-card>
      </v-col>

      <v-col cols="12" lg="8">
        <v-card>
          <v-card-item>
            <v-card-title>{{ t('mqtt.settings.title') }}</v-card-title>
            <v-card-subtitle>{{ t('mqtt.settings.subtitle') }}</v-card-subtitle>
          </v-card-item>
          <v-card-text>
            <v-form class="d-flex flex-column ga-4" @submit.prevent="save">
              <v-switch v-model="enabled" color="primary" :label="t('mqtt.fields.enabled')" :hint="t('mqtt.hints.enabled')" persistent-hint :disabled="formDisabled" />

              <v-row>
                <v-col cols="12" md="8">
                  <v-text-field v-model="host" :label="t('mqtt.fields.host')" :error-messages="hostError" placeholder="homeassistant.local" maxlength="253" :disabled="formDisabled" />
                </v-col>
                <v-col cols="12" md="4">
                  <v-number-input v-model="port" :label="t('mqtt.fields.port')" :error-messages="portError" :min="1" :max="65535" control-variant="stacked" :disabled="formDisabled" />
                </v-col>
              </v-row>

              <v-text-field v-model="username" :label="t('mqtt.fields.username')" maxlength="128" autocomplete="username" :disabled="formDisabled" />
              <v-text-field
                v-model="password"
                :label="t('mqtt.fields.password')"
                type="password"
                autocomplete="new-password"
                maxlength="256"
                :hint="storedConfig.passwordConfigured ? t('mqtt.hints.passwordStored') : t('mqtt.hints.password')"
                persistent-hint
                :disabled="formDisabled || removePassword"
              />
              <v-checkbox v-if="storedConfig.passwordConfigured" v-model="removePassword" :label="t('mqtt.fields.removePassword')" hide-details :disabled="formDisabled" />

              <v-expansion-panels v-model="advancedPanel" variant="accordion">
                <v-expansion-panel value="advanced">
                  <v-expansion-panel-title>{{ t('mqtt.advanced.title') }}</v-expansion-panel-title>
                  <v-expansion-panel-text>
                    <div class="d-flex flex-column ga-4">
                      <v-switch v-model="tls" color="primary" :label="t('mqtt.fields.tls')" :hint="t('mqtt.hints.tls')" persistent-hint :disabled="formDisabled" />
                      <v-textarea
                        v-if="tls"
                        v-model="caCertPem"
                        :label="t('mqtt.fields.caCert')"
                        :hint="storedConfig.caCertConfigured ? t('mqtt.hints.caStored') : t('mqtt.hints.caCert')"
                        persistent-hint
                        rows="5"
                        auto-grow
                        :disabled="formDisabled || removeCaCert"
                      />
                      <v-checkbox v-if="tls && storedConfig.caCertConfigured" v-model="removeCaCert" :label="t('mqtt.fields.removeCaCert')" hide-details :disabled="formDisabled" />
                      <v-switch v-if="tls" v-model="skipHostnameCheck" color="warning" :label="t('mqtt.fields.skipHostnameCheck')" :hint="t('mqtt.hints.skipHostnameCheck')" persistent-hint :disabled="formDisabled" />
                      <v-divider />
                      <v-text-field v-model="discoveryPrefix" :label="t('mqtt.fields.discoveryPrefix')" :error-messages="discoveryPrefixError" maxlength="128" :hint="t('mqtt.hints.discoveryPrefix')" persistent-hint :disabled="formDisabled" />
                      <v-text-field v-model="baseTopic" :label="t('mqtt.fields.baseTopic')" :error-messages="baseTopicError" maxlength="128" :hint="t('mqtt.hints.baseTopic')" persistent-hint :disabled="formDisabled" />
                      <v-number-input v-model="heartbeatSeconds" :label="t('mqtt.fields.heartbeat')" :error-messages="heartbeatError" :min="10" :max="3600" :step="10" control-variant="stacked" suffix="s" :disabled="formDisabled" />
                    </div>
                  </v-expansion-panel-text>
                </v-expansion-panel>
              </v-expansion-panels>

              <v-alert type="info" variant="tonal" :text="t('mqtt.settings.scope')" />
              <v-alert v-if="saveError" type="error" variant="tonal" :title="t('mqtt.errors.save')" :text="saveError" role="alert" />

              <div class="d-flex flex-wrap justify-end ga-2">
                <v-btn variant="text" :disabled="formDisabled || !dirty" @click="discardChanges">
                  <template #prepend><Undo2 :size="17" /></template>
                  {{ t('mqtt.actions.discard') }}
                </v-btn>
                <v-btn color="primary" variant="flat" type="submit" :loading="saving" :disabled="formDisabled || Boolean(localValidation)">
                  <template #prepend><Save :size="17" /></template>
                  {{ enabled ? t('mqtt.actions.saveAndConnect') : t('mqtt.actions.save') }}
                </v-btn>
              </div>
            </v-form>
          </v-card-text>
        </v-card>
      </v-col>
    </v-row>
  </div>
</template>

<script setup>
import { computed, ref, watch } from 'vue'
import { useI18n } from 'vue-i18n'
import {
  ArrowLeft,
  ArrowRight,
  Download,
  RefreshCw,
  RotateCcw,
  Undo2,
  Upload,
  Waypoints,
} from '@lucide/vue'
import PageHeader from '../components/ui/PageHeader.vue'
import { useBridgeStatus } from '../composables/useBridgeStatus'
import { useUnsavedChanges } from '../composables/useUnsavedChanges'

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
  h2StatusLoading: {
    type: Boolean,
    default: false,
  },
  h2StatusError: {
    type: String,
    default: '',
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
  saveAndTest: (payload) => typeof payload === 'object' && payload !== null,
  finishSetup: null,
  backup: null,
  restore: (file) => typeof File === 'undefined' || file instanceof File,
  refreshH2Status: null,
})

const { t } = useI18n({ useScope: 'global' })
const currentStep = ref(1)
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
const additionalOptionsPanels = ref(null)
const completionDialogOpen = ref(false)
const h2Verified = ref(false)
const h2Skipped = ref(false)
const zigbeeVerified = ref(false)
const zigbeeSkipped = ref(false)

const tlsModeOptions = computed(() => [
  { value: 'system', label: t('setup.tls.system') },
  { value: 'custom_ca', label: t('setup.tls.customCa') },
  { value: 'insecure', label: t('setup.tls.insecure') },
])

const webSocketTlsModeOptions = computed(() => [
  { value: 'inherit', label: t('setup.tls.inherit') },
  ...tlsModeOptions.value,
])

const stepItems = computed(() => [
  { title: t('setup.steps.ha.title'), subtitle: t('setup.steps.ha.subtitle'), value: 1 },
  { title: t('setup.steps.h2.title'), subtitle: t('setup.steps.h2.subtitle'), value: 2 },
  { title: t('setup.steps.zigbee.title'), subtitle: t('setup.steps.zigbee.subtitle'), value: 3 },
  { title: t('setup.steps.finish.title'), subtitle: t('setup.steps.finish.subtitle'), value: 4 },
])

const haConfig = computed(() => props.config?.config?.ha ?? {})
const setupCompleted = computed(() => props.config?.config?.setupCompleted === true)
const advancedMode = computed(() => props.uiMode === 'advanced' || props.uiMode === 'debug')
const haConfigured = computed(() => Boolean(haConfig.value.tokenConfigured))
const haStoredReady = computed(() => Boolean(haConfig.value.url && haConfigured.value))
const haCaConfigured = computed(() => Boolean(haConfig.value.caCertConfigured))
const advancedConnectionConfigured = computed(() => Boolean(
  haConfig.value.connectAddress
  || (haConfig.value.tlsMode && haConfig.value.tlsMode !== 'system')
  || (haConfig.value.webSocketTlsMode && haConfig.value.webSocketTlsMode !== 'inherit')
  || haConfig.value.caCertConfigured
  || haConfig.value.skipCertCommonNameCheck,
))

const {
  h2Reachable,
  h2Zigbee,
  h2RestartPending,
  zigbeeStatusLabel,
  h2Version,
} = useBridgeStatus(props)

const dirty = computed(() => JSON.stringify(currentConfigurationState()) !== JSON.stringify(storedConfigurationState()))
const haFormReady = computed(() => Boolean(
  haUrl.value.trim()
  && (haToken.value.trim() || haConfigured.value)
  && (
    (haTlsMode.value !== 'custom_ca' && haWebSocketTlsMode.value !== 'custom_ca')
    || haCaCertPem.value.trim()
    || haCaConfigured.value
  ),
))
const haVerified = computed(() => Boolean(
  props.haConnectResult?.connected
  && !dirty.value
  && !props.saving
  && !props.haConnectTesting,
))
const h2Ready = computed(() => h2Reachable.value && !h2RestartPending.value)
const zigbeeReady = computed(() => Boolean(
  h2Ready.value
  && !h2Zigbee.value.restartRequired
  && (h2Zigbee.value.started || h2Zigbee.value.joined || h2Zigbee.value.waitingForConfig),
))
const setupCanComplete = computed(() => Boolean(
  haVerified.value
  && h2Verified.value
  && !h2Skipped.value
  && h2Ready.value
  && zigbeeVerified.value
  && !zigbeeSkipped.value
  && zigbeeReady.value,
))
const finishActionLabel = computed(() => (
  setupCanComplete.value && !setupCompleted.value
    ? t('setup.actions.completeAndMap')
    : t('setup.actions.openMappings')
))
const h2StateText = computed(() => {
  if (h2RestartPending.value) {
    return t('setup.h2.restartPending')
  }
  return h2Reachable.value ? t('setup.h2.online') : t('setup.h2.offline')
})
const zigbeeStateText = computed(() => zigbeeStatusLabel.value || t('setup.status.unknown'))
const storedValueItems = computed(() => [
  { label: t('setup.fields.haUrl'), value: haConfig.value.url || t('setup.status.notConfigured') },
  { label: t('setup.fields.connectAddress'), value: haConfig.value.connectAddress || t('setup.status.automatic') },
  { label: t('setup.fields.token'), value: haConfigured.value ? t('setup.status.configured') : t('setup.status.missing') },
  { label: t('setup.fields.tls'), value: haConfig.value.tlsMode || 'system' },
  { label: t('setup.fields.webSocketTls'), value: haConfig.value.webSocketTlsMode || 'inherit' },
  { label: t('setup.details.runtime'), value: props.health?.ha ?? t('setup.status.unknown') },
])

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

watch(h2Ready, (ready) => {
  if (!ready) {
    h2Verified.value = false
  }
})

watch(zigbeeReady, (ready) => {
  if (!ready) {
    zigbeeVerified.value = false
  }
})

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

function configurationPayload() {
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

  return {
    deviceName: deviceName.value.trim() || 'Zigbee Mirror',
    ha,
  }
}

function saveAndTestConfiguration() {
  emit('saveAndTest', configurationPayload())
}

function continueFromHa() {
  if (haVerified.value) {
    currentStep.value = 2
  }
}

function continueFromH2() {
  if (!h2Ready.value) {
    return
  }
  h2Verified.value = true
  h2Skipped.value = false
  currentStep.value = 3
}

function skipH2() {
  h2Verified.value = false
  h2Skipped.value = true
  currentStep.value = 3
}

function continueFromZigbee() {
  if (!zigbeeReady.value) {
    return
  }
  zigbeeVerified.value = true
  zigbeeSkipped.value = false
  currentStep.value = 4
}

function skipZigbee() {
  zigbeeVerified.value = false
  zigbeeSkipped.value = true
  currentStep.value = 4
}

function finishSetup() {
  if (setupCanComplete.value && !setupCompleted.value) {
    emit('finishSetup')
    return
  }
  emit('navigate', 'mappings')
}

function confirmCompletionFallback() {
  completionDialogOpen.value = false
  emit('finishSetup')
}

function restoreConfiguration() {
  if (restoreFile.value) {
    emit('restore', restoreFile.value)
  }
}
</script>

<template>
  <div class="page-stack">
    <PageHeader :title="t('setup.title')" :subtitle="t('setup.subtitle')" />

    <v-alert
      v-if="setupCompleted"
      :title="t('setup.completed.title')"
      :text="t('setup.completed.text')"
      type="info"
      variant="tonal"
    />

    <v-stepper
      v-model="currentStep"
      :items="stepItems"
      color="primary"
      mobile-breakpoint="md"
      hide-actions
      flat
      border
    >
      <template #item="{ value }">
        <section v-if="value === 1" aria-labelledby="setup-ha-heading">
          <h2 id="setup-ha-heading" class="text-h6 mb-2">{{ t('setup.steps.ha.heading') }}</h2>
          <p class="text-body-2 text-medium-emphasis mb-6">{{ t('setup.steps.ha.description') }}</p>

          <v-form class="d-flex flex-column ga-4" @submit.prevent="saveAndTestConfiguration">
            <v-text-field
              v-model="deviceName"
              :label="t('setup.fields.deviceName')"
              maxlength="32"
              :disabled="saving || haConnectTesting"
              :hint="t('setup.hints.deviceName')"
              persistent-hint
            />

            <v-text-field
              v-model="haUrl"
              :label="t('setup.fields.haUrl')"
              type="url"
              maxlength="160"
              placeholder="https://homeassistant.local:8123"
              :disabled="saving || haConnectTesting"
              :hint="t('setup.hints.haUrl')"
              persistent-hint
            />

            <v-text-field
              v-model="haToken"
              :label="t('setup.fields.token')"
              type="password"
              maxlength="512"
              autocomplete="new-password"
              :placeholder="haConfigured ? t('setup.placeholders.tokenConfigured') : t('setup.placeholders.token')"
              :disabled="saving || haConnectTesting"
              :hint="t('setup.hints.token')"
              persistent-hint
            />

            <v-expansion-panels v-model="advancedConnectionPanels" variant="accordion">
              <v-expansion-panel value="advanced">
                <v-expansion-panel-title>{{ t('setup.advancedConnection.title') }}</v-expansion-panel-title>
                <v-expansion-panel-text>
                  <div class="d-flex flex-column ga-4 pt-2">
                    <v-text-field
                      v-model="haConnectAddress"
                      :label="t('setup.fields.connectAddress')"
                      maxlength="96"
                      placeholder="192.168.1.50 or 192.168.1.50:8123"
                      :disabled="saving || haConnectTesting"
                      :hint="t('setup.hints.connectAddress')"
                      persistent-hint
                    />

                    <v-row dense>
                      <v-col cols="12" md="6">
                        <v-select
                          v-model="haTlsMode"
                          :label="t('setup.fields.tls')"
                          :items="tlsModeOptions"
                          item-title="label"
                          item-value="value"
                          :disabled="saving || haConnectTesting"
                          hide-details
                        />
                      </v-col>
                      <v-col cols="12" md="6">
                        <v-select
                          v-model="haWebSocketTlsMode"
                          :label="t('setup.fields.webSocketTls')"
                          :items="webSocketTlsModeOptions"
                          item-title="label"
                          item-value="value"
                          :disabled="saving || haConnectTesting"
                          hide-details
                        />
                      </v-col>
                    </v-row>

                    <v-textarea
                      v-if="haTlsMode === 'custom_ca' || haWebSocketTlsMode === 'custom_ca'"
                      v-model="haCaCertPem"
                      :label="t('setup.fields.caCertificate')"
                      rows="8"
                      maxlength="3900"
                      spellcheck="false"
                      :placeholder="haCaConfigured ? t('setup.placeholders.caConfigured') : '-----BEGIN CERTIFICATE-----'"
                      :disabled="saving || haConnectTesting"
                      :hint="t('setup.hints.caCertificate')"
                      persistent-hint
                    />

                    <v-checkbox
                      v-if="haTlsMode !== 'insecure' || (haWebSocketTlsMode !== 'inherit' && haWebSocketTlsMode !== 'insecure')"
                      v-model="haSkipCertCommonNameCheck"
                      color="primary"
                      :label="t('setup.fields.skipHostnameCheck')"
                      :disabled="saving || haConnectTesting"
                      hide-details
                    />

                    <v-alert v-if="haTlsMode === 'insecure'" :text="t('setup.warnings.insecureTls')" type="warning" variant="tonal" />
                    <v-alert v-if="haWebSocketTlsMode === 'insecure'" :text="t('setup.warnings.insecureWebSocket')" type="warning" variant="tonal" />
                  </div>
                </v-expansion-panel-text>
              </v-expansion-panel>
            </v-expansion-panels>

            <v-alert
              v-if="haConnectResult"
              :title="haConnectResult.connected ? t('setup.ha.connected') : t('setup.ha.failed')"
              :text="haConnectResult.message || undefined"
              :type="haConnectResult.connected ? 'success' : 'warning'"
              variant="tonal"
            />
            <v-alert v-if="saveError" :title="t('setup.errors.save')" :text="saveError" type="error" role="alert" />
            <v-alert v-if="haConnectError" :title="t('setup.errors.haTest')" :text="haConnectError" type="error" role="alert" />

            <v-card-actions class="px-0 flex-wrap ga-2">
              <v-btn
                color="primary"
                :variant="haVerified ? 'outlined' : 'flat'"
                type="submit"
                :loading="saving || haConnectTesting"
                :disabled="saving || haConnectTesting || !haFormReady"
              >
                <template #prepend>
                  <RefreshCw :size="17" :class="{ 'is-spinning': haConnectTesting }" />
                </template>
                {{ t('setup.actions.saveAndTest') }}
              </v-btn>
              <v-btn variant="text" :disabled="saving || haConnectTesting || !dirty" @click="discardChanges">
                <template #prepend><Undo2 :size="17" /></template>
                {{ t('setup.actions.discard') }}
              </v-btn>
              <v-spacer class="d-none d-sm-flex" />
              <v-btn color="primary" variant="flat" :disabled="!haVerified" @click="continueFromHa">
                {{ t('setup.actions.continue') }}
                <template #append><ArrowRight :size="17" /></template>
              </v-btn>
            </v-card-actions>
          </v-form>
        </section>

        <section v-else-if="value === 2" aria-labelledby="setup-h2-heading">
          <h2 id="setup-h2-heading" class="text-h6 mb-2">{{ t('setup.steps.h2.heading') }}</h2>
          <p class="text-body-2 text-medium-emphasis mb-6">{{ t('setup.steps.h2.description') }}</p>

          <v-list lines="two" density="comfortable" border rounded>
            <v-list-item :title="t('setup.h2.connection')" :subtitle="h2Link?.transport || t('setup.status.unknown')">
              <template #append>
                <v-chip :color="h2Ready ? 'success' : 'warning'" size="small">{{ h2StateText }}</v-chip>
              </template>
            </v-list-item>
            <v-divider />
            <v-list-item :title="t('setup.h2.firmware')" :subtitle="h2Version" />
          </v-list>

          <v-alert v-if="h2RestartPending" :text="t('setup.h2.restartRequired')" type="warning" variant="tonal" class="mt-4" />
          <v-alert v-if="h2StatusError" :title="t('setup.errors.h2Check')" :text="h2StatusError" type="error" role="alert" class="mt-4" />

          <v-card-actions class="px-0 mt-4 flex-wrap ga-2">
            <v-btn variant="text" @click="currentStep = 1">
              <template #prepend><ArrowLeft :size="17" /></template>
              {{ t('setup.actions.back') }}
            </v-btn>
            <v-btn variant="outlined" :loading="h2StatusLoading" :disabled="h2StatusLoading" @click="$emit('refreshH2Status')">
              <template #prepend><RefreshCw :size="17" :class="{ 'is-spinning': h2StatusLoading }" /></template>
              {{ t('setup.actions.checkAgain') }}
            </v-btn>
            <v-btn variant="text" :disabled="h2StatusLoading" @click="skipH2">{{ t('setup.actions.skip') }}</v-btn>
            <v-spacer class="d-none d-sm-flex" />
            <v-btn color="primary" variant="flat" :disabled="!h2Ready || h2StatusLoading" @click="continueFromH2">
              {{ t('setup.actions.continue') }}
              <template #append><ArrowRight :size="17" /></template>
            </v-btn>
          </v-card-actions>
        </section>

        <section v-else-if="value === 3" aria-labelledby="setup-zigbee-heading">
          <h2 id="setup-zigbee-heading" class="text-h6 mb-2">{{ t('setup.steps.zigbee.heading') }}</h2>
          <p class="text-body-2 text-medium-emphasis mb-6">{{ t('setup.steps.zigbee.description') }}</p>

          <v-list lines="two" density="comfortable" border rounded>
            <v-list-item :title="t('setup.zigbee.stack')" :subtitle="t('setup.zigbee.stackDetail')">
              <template #append>
                <v-chip :color="zigbeeReady ? 'success' : 'warning'" size="small">{{ zigbeeStateText }}</v-chip>
              </template>
            </v-list-item>
            <v-divider />
            <v-list-item :title="t('setup.zigbee.pairing')" :subtitle="t('setup.zigbee.pairingAfterMappings')" />
          </v-list>

          <v-alert
            v-if="h2Zigbee.waitingForConfig"
            :text="t('setup.zigbee.waitingForMappings')"
            type="info"
            variant="tonal"
            class="mt-4"
          />
          <v-alert v-if="h2StatusError" :title="t('setup.errors.zigbeeCheck')" :text="h2StatusError" type="error" role="alert" class="mt-4" />

          <v-card-actions class="px-0 mt-4 flex-wrap ga-2">
            <v-btn variant="text" @click="currentStep = 2">
              <template #prepend><ArrowLeft :size="17" /></template>
              {{ t('setup.actions.back') }}
            </v-btn>
            <v-btn variant="outlined" :loading="h2StatusLoading" :disabled="h2StatusLoading" @click="$emit('refreshH2Status')">
              <template #prepend><RefreshCw :size="17" :class="{ 'is-spinning': h2StatusLoading }" /></template>
              {{ t('setup.actions.checkAgain') }}
            </v-btn>
            <v-btn variant="text" :disabled="h2StatusLoading" @click="skipZigbee">{{ t('setup.actions.skip') }}</v-btn>
            <v-spacer class="d-none d-sm-flex" />
            <v-btn color="primary" variant="flat" :disabled="!zigbeeReady || h2StatusLoading" @click="continueFromZigbee">
              {{ t('setup.actions.continue') }}
              <template #append><ArrowRight :size="17" /></template>
            </v-btn>
          </v-card-actions>
        </section>

        <section v-else aria-labelledby="setup-finish-heading">
          <h2 id="setup-finish-heading" class="text-h6 mb-2">{{ t('setup.steps.finish.heading') }}</h2>
          <p class="text-body-2 text-medium-emphasis mb-6">{{ t('setup.steps.finish.description') }}</p>

          <v-list lines="two" density="comfortable" border rounded>
            <v-list-item :title="t('setup.steps.ha.title')" :subtitle="haVerified ? t('setup.status.connectionVerified') : t('setup.status.verificationRequired')">
              <template #append>
                <v-chip :color="haVerified ? 'success' : 'warning'" size="small">
                  {{ haVerified ? t('setup.status.verified') : t('setup.status.incomplete') }}
                </v-chip>
              </template>
            </v-list-item>
            <v-divider />
            <v-list-item :title="t('setup.steps.h2.title')" :subtitle="h2Skipped ? t('setup.status.skippedDetail') : h2StateText">
              <template #append>
                <v-chip :color="h2Verified && h2Ready ? 'success' : 'warning'" size="small">
                  {{ h2Skipped ? t('setup.status.skipped') : h2Verified && h2Ready ? t('setup.status.verified') : t('setup.status.incomplete') }}
                </v-chip>
              </template>
            </v-list-item>
            <v-divider />
            <v-list-item :title="t('setup.steps.zigbee.title')" :subtitle="zigbeeSkipped ? t('setup.status.skippedDetail') : zigbeeStateText">
              <template #append>
                <v-chip :color="zigbeeVerified && zigbeeReady ? 'success' : 'warning'" size="small">
                  {{ zigbeeSkipped ? t('setup.status.skipped') : zigbeeVerified && zigbeeReady ? t('setup.status.verified') : t('setup.status.incomplete') }}
                </v-chip>
              </template>
            </v-list-item>
          </v-list>

          <v-alert
            v-if="setupCanComplete"
            :title="t('setup.finish.readyTitle')"
            :text="t('setup.finish.readyText')"
            type="success"
            variant="tonal"
            class="mt-4"
          />
          <v-alert
            v-else-if="setupCompleted"
            :title="t('setup.finish.existingTitle')"
            :text="t('setup.finish.existingText')"
            type="info"
            variant="tonal"
            class="mt-4"
          />
          <v-alert
            v-else
            :title="t('setup.finish.incompleteTitle')"
            :text="t('setup.finish.incompleteText')"
            type="warning"
            variant="tonal"
            class="mt-4"
          />

          <v-card-actions class="px-0 mt-4 flex-wrap ga-2">
            <v-btn variant="text" @click="currentStep = 3">
              <template #prepend><ArrowLeft :size="17" /></template>
              {{ t('setup.actions.back') }}
            </v-btn>
            <v-spacer class="d-none d-sm-flex" />
            <v-btn color="primary" variant="flat" :loading="saving" :disabled="saving" @click="finishSetup">
              <template #prepend><Waypoints :size="17" /></template>
              {{ finishActionLabel }}
            </v-btn>
          </v-card-actions>
        </section>
      </template>
    </v-stepper>

    <v-expansion-panels v-model="additionalOptionsPanels" variant="accordion">
      <v-expansion-panel value="additional">
        <v-expansion-panel-title>{{ t('setup.additional.title') }}</v-expansion-panel-title>
        <v-expansion-panel-text>
          <h2 class="text-subtitle-1 font-weight-medium mb-2">{{ t('setup.details.title') }}</h2>
          <v-list lines="two" density="compact">
            <v-list-item v-for="item in storedValueItems" :key="item.label" :title="item.label" :subtitle="item.value" />
          </v-list>

          <div v-if="haConnectResult?.request" class="mt-4">
            <h3 class="text-subtitle-2 mb-2">{{ t('setup.details.lastTest') }}</h3>
            <v-table density="compact">
              <tbody>
                <tr>
                  <th scope="row">{{ t('setup.details.requestUrl') }}</th>
                  <td>{{ haConnectResult.request.url || t('setup.status.unknown') }}</td>
                </tr>
                <tr>
                  <th scope="row">{{ t('setup.details.connectEndpoint') }}</th>
                  <td>{{ haConnectResult.request.connectHost || t('setup.status.unknown') }}:{{ haConnectResult.request.connectPort || 0 }}</td>
                </tr>
                <tr>
                  <th scope="row">{{ t('setup.details.httpStatus') }}</th>
                  <td>{{ haConnectResult.status || t('setup.status.unknown') }}</td>
                </tr>
              </tbody>
            </v-table>
          </div>

          <v-divider class="my-6" />

          <h2 class="text-subtitle-1 font-weight-medium mb-1">{{ t('setup.backup.title') }}</h2>
          <p class="text-body-2 text-medium-emphasis mb-4">{{ t('setup.backup.description') }}</p>
          <v-btn variant="outlined" :loading="backupLoading" :disabled="backupLoading || restoring" @click="$emit('backup')">
            <template #prepend><Download :size="17" /></template>
            {{ t('setup.actions.downloadBackup') }}
          </v-btn>

          <v-form class="d-flex flex-column ga-4 mt-4" @submit.prevent="restoreConfiguration">
            <v-file-input
              :label="t('setup.fields.backupFile')"
              accept="application/json,.json"
              :disabled="restoring"
              show-size
              @update:model-value="restoreFile = Array.isArray($event) ? $event[0] : $event"
            />
            <v-btn color="primary" variant="tonal" type="submit" :loading="restoring" :disabled="!restoreFile || restoring || backupLoading">
              <template #prepend><Upload :size="17" /></template>
              {{ t('setup.actions.restoreBackup') }}
            </v-btn>
          </v-form>
          <v-alert v-if="backupError" :title="t('setup.errors.backup')" :text="backupError" type="error" role="alert" class="mt-4" />
          <v-alert v-if="restoreError" :title="t('setup.errors.restore')" :text="restoreError" type="error" role="alert" class="mt-4" />

          <template v-if="advancedMode && !setupCompleted">
            <v-divider class="my-6" />
            <h2 class="text-subtitle-1 font-weight-medium mb-1">{{ t('setup.fallback.title') }}</h2>
            <p class="text-body-2 text-medium-emphasis mb-4">{{ t('setup.fallback.description') }}</p>
            <v-alert v-if="!haStoredReady" :text="t('setup.fallback.haRequired')" type="warning" variant="tonal" class="mb-4" />
            <v-btn
              color="warning"
              variant="outlined"
              :disabled="!haStoredReady || dirty || saving"
              @click="completionDialogOpen = true"
            >
              <template #prepend><RotateCcw :size="17" /></template>
              {{ t('setup.actions.markComplete') }}
            </v-btn>
          </template>
        </v-expansion-panel-text>
      </v-expansion-panel>
    </v-expansion-panels>

    <p class="text-body-2 text-medium-emphasis">{{ t('setup.footer') }}</p>

    <v-dialog v-model="completionDialogOpen" max-width="520" aria-labelledby="setup-completion-dialog-title">
      <v-card>
        <v-card-title id="setup-completion-dialog-title">{{ t('setup.fallback.dialogTitle') }}</v-card-title>
        <v-card-text>{{ t('setup.fallback.dialogText') }}</v-card-text>
        <v-card-actions>
          <v-spacer />
          <v-btn variant="text" @click="completionDialogOpen = false">{{ t('setup.actions.cancel') }}</v-btn>
          <v-btn color="warning" variant="flat" :loading="saving" :disabled="saving" @click="confirmCompletionFallback">
            {{ t('setup.actions.markComplete') }}
          </v-btn>
        </v-card-actions>
      </v-card>
    </v-dialog>
  </div>
</template>

<script setup>
import { computed } from 'vue'
import { ArrowRight, RefreshCw } from '@lucide/vue'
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
  ota: {
    type: Object,
    default: null,
  },
  loading: {
    type: Boolean,
    default: false,
  },
})

const emit = defineEmits({
  navigate: (id) => typeof id === 'string' && id.length > 0,
  refresh: null,
})

const mappings = computed(() => props.config?.config?.mappings ?? [])
const setupRequired = computed(() => props.config?.setupRequired === true)
const haConfigured = computed(() => Boolean(props.config?.config?.ha?.tokenConfigured))
const haConnected = computed(() => props.health?.ha === 'connected')
const h2Reachable = computed(() => Boolean(props.h2Status?.reachable))
const h2Zigbee = computed(() => props.h2Status?.zigbee ?? {})
const h2RestartPending = computed(() => Boolean(props.h2Link?.requiresRestart))
const zigbeeConnected = computed(() => Boolean(h2Zigbee.value.joined))
const zigbeeStatusLabel = computed(() => {
  if (h2Reachable.value) {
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
const p4Version = computed(() => props.health?.version ?? props.ota?.app?.version ?? '-')
const h2Version = computed(() => props.h2Status?.firmware?.version ?? '-')

const summaryItems = computed(() => [
  {
    label: 'P4 host',
    value: props.health?.ok ? 'Online' : 'Unknown',
    detail: p4Version.value,
    tone: props.health?.ok ? 'success' : 'neutral',
  },
  {
    label: 'Home Assistant',
    value: haConnected.value ? 'Connected' : haConfigured.value ? 'Configured' : 'Not configured',
    detail: props.health?.ha ?? 'unknown',
    tone: haConnected.value ? 'success' : 'warning',
  },
  {
    label: 'H2 radio',
    value: h2Reachable.value ? 'Online' : h2RestartPending.value ? 'Restart pending' : 'Offline',
    detail: h2Reachable.value ? h2Version.value : props.h2Status?.message ?? props.h2Link?.transport ?? 'unknown',
    tone: h2Reachable.value ? 'success' : 'warning',
  },
  {
    label: 'Zigbee',
    value: zigbeeStatusLabel.value,
    detail: `${mappings.value.length} mappings`,
    tone: zigbeeConnected.value ? 'success' : 'warning',
  },
])

const nextAction = computed(() => {
  if (setupRequired.value) {
    return {
      title: 'Finish setup',
      detail: 'Admin and Home Assistant configuration are not complete.',
      target: 'setup',
      tone: 'warning',
    }
  }

  if (!haConnected.value) {
    return {
      title: haConfigured.value ? 'Check Home Assistant' : 'Configure Home Assistant',
      detail: props.health?.ha ?? 'Home Assistant is not connected.',
      target: 'setup',
      tone: 'warning',
    }
  }

  if (h2RestartPending.value) {
    return {
      title: 'Restart P4',
      detail: 'The selected H2 transport is waiting for a restart.',
      target: 'connections',
      tone: 'warning',
    }
  }

  if (!h2Reachable.value) {
    return {
      title: 'Check H2 connection',
      detail: props.h2Status?.message ?? 'H2 did not answer the runtime status request.',
      target: 'connections',
      tone: 'warning',
    }
  }

  if (mappings.value.length === 0) {
    return {
      title: 'Add mappings',
      detail: 'No Home Assistant entities are mirrored to Zigbee endpoints yet.',
      target: 'mappings',
      tone: 'warning',
    }
  }

  if (!zigbeeConnected.value) {
    return {
      title: 'Pair Zigbee',
      detail: zigbeeStatusLabel.value,
      target: 'connections',
      tone: 'warning',
    }
  }

  return {
    title: 'Bridge ready',
    detail: 'P4, Home Assistant, H2 and Zigbee have usable runtime state.',
    target: '',
    tone: 'success',
  }
})

const runtimeItems = computed(() => [
  { label: 'P4 firmware', value: p4Version.value },
  { label: 'P4 build', value: props.health?.build?.compact ?? props.health?.build?.timestamp ?? '-' },
  { label: 'H2 transport', value: props.h2Link?.transport ?? props.health?.h2LinkTransport ?? '-' },
  { label: 'H2 firmware', value: h2Version.value },
  { label: 'HA token', value: haConfigured.value ? 'configured' : 'missing' },
  { label: 'OTA state', value: props.ota?.state ?? '-' },
])

function navigateToAction() {
  if (nextAction.value.target) {
    emit('navigate', nextAction.value.target)
  }
}
</script>

<template>
  <div class="page-stack">
    <PageHeader title="Dashboard" subtitle="Bridge readiness and runtime summary">
      <template #actions>
        <v-btn variant="outlined" size="small" :disabled="loading" :loading="loading" @click="$emit('refresh')">
          <template #prepend>
            <RefreshCw :size="16" :class="{ 'is-spinning': loading }" />
          </template>
          Refresh
        </v-btn>
      </template>
    </PageHeader>

    <div v-if="loading && !health && !config" class="state-block state-block--loading" role="status" aria-live="polite">
      <v-progress-circular color="primary" indeterminate size="22" width="3" aria-hidden="true" />
      <span>Loading bridge state</span>
    </div>

    <v-row dense tag="section" aria-label="Bridge summary">
      <v-col v-for="item in summaryItems" :key="item.label" cols="12" sm="6" lg="3">
        <v-card tag="article" class="summary-tile" variant="flat">
          <span>{{ item.label }}</span>
          <strong>{{ item.value }}</strong>
          <small>{{ item.detail }}</small>
          <v-chip size="small" :color="toneColor(item.tone)">{{ item.tone }}</v-chip>
        </v-card>
      </v-col>
    </v-row>

    <v-card class="panel-card" variant="flat">
      <v-card-item>
        <v-card-title>Next Action</v-card-title>
      </v-card-item>
      <v-card-text>
        <div class="next-action">
          <div>
            <v-chip size="small" :color="toneColor(nextAction.tone)">
              {{ nextAction.tone === 'success' ? 'ready' : 'attention' }}
            </v-chip>
            <strong>{{ nextAction.title }}</strong>
            <p>{{ nextAction.detail }}</p>
          </div>
          <v-btn v-if="nextAction.target" color="primary" variant="flat" @click="navigateToAction">
            <template #prepend>
              <ArrowRight :size="17" />
            </template>
            Open
          </v-btn>
        </div>
      </v-card-text>
    </v-card>

    <v-card class="panel-card" variant="flat">
      <v-card-item>
        <v-card-title>Runtime Details</v-card-title>
      </v-card-item>
      <v-card-text>
        <div class="detail-grid">
          <div v-for="item in runtimeItems" :key="item.label">
            <span>{{ item.label }}</span>
            <strong>{{ item.value }}</strong>
          </div>
        </div>
      </v-card-text>
    </v-card>
  </div>
</template>

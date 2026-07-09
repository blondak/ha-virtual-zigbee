<script setup>
import { computed } from 'vue'
import { ArrowRight, RefreshCw } from '@lucide/vue'
import BaseButton from '../components/ui/BaseButton.vue'
import BaseCard from '../components/ui/BaseCard.vue'
import LoadingState from '../components/ui/LoadingState.vue'
import PageHeader from '../components/ui/PageHeader.vue'
import StatusBadge from '../components/ui/StatusBadge.vue'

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
        <BaseButton variant="secondary" size="sm" :disabled="loading" :loading="loading" @click="$emit('refresh')">
          <template #icon>
            <RefreshCw :size="16" :class="{ 'is-spinning': loading }" />
          </template>
          Refresh
        </BaseButton>
      </template>
    </PageHeader>

    <LoadingState v-if="loading && !health && !config" label="Loading bridge state" />

    <section class="summary-grid" aria-label="Bridge summary">
      <article v-for="item in summaryItems" :key="item.label" class="summary-tile">
        <span>{{ item.label }}</span>
        <strong>{{ item.value }}</strong>
        <small>{{ item.detail }}</small>
        <StatusBadge :label="item.tone" :tone="item.tone" />
      </article>
    </section>

    <BaseCard title="Next Action" :tone="nextAction.tone === 'warning' ? 'danger' : 'default'">
      <div class="next-action">
        <div>
          <StatusBadge :label="nextAction.tone === 'success' ? 'ready' : 'attention'" :tone="nextAction.tone" />
          <strong>{{ nextAction.title }}</strong>
          <p>{{ nextAction.detail }}</p>
        </div>
        <BaseButton v-if="nextAction.target" variant="primary" @click="navigateToAction">
          <template #icon>
            <ArrowRight :size="17" />
          </template>
          Open
        </BaseButton>
      </div>
    </BaseCard>

    <BaseCard title="Runtime Details">
      <div class="detail-grid">
        <div v-for="item in runtimeItems" :key="item.label">
          <span>{{ item.label }}</span>
          <strong>{{ item.value }}</strong>
        </div>
      </div>
    </BaseCard>
  </div>
</template>

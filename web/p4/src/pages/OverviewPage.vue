<script setup>
import { computed } from 'vue'
import { ArrowRight, CircleAlert, CircleCheck } from '@lucide/vue'
import PageHeader from '../components/ui/PageHeader.vue'
import StatusSummaryCard from '../components/ui/StatusSummaryCard.vue'
import { useBridgeStatus } from '../composables/useBridgeStatus'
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
})

const {
  mappings,
  setupRequired,
  haConfigured,
  haConnected,
  h2Reachable,
  h2RestartPending,
  zigbeeConnected,
  zigbeeStatusLabel,
  p4Version,
  h2Version,
  statusItems: summaryItems,
} = useBridgeStatus(props)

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
const runtimeColumns = computed(() => [
  runtimeItems.value.slice(0, 2),
  runtimeItems.value.slice(2, 4),
  runtimeItems.value.slice(4, 6),
])
const nextActionIcon = computed(() => (nextAction.value.tone === 'success' ? CircleCheck : CircleAlert))

function navigateToAction() {
  if (nextAction.value.target) {
    emit('navigate', nextAction.value.target)
  }
}

</script>

<template>
  <div class="page-stack dashboard-page">
    <PageHeader title="Dashboard" subtitle="Bridge readiness and runtime summary" />

    <div v-if="loading && !health && !config" class="state-block state-block--loading" role="status" aria-live="polite">
      <v-progress-circular color="primary" indeterminate size="22" width="3" aria-hidden="true" />
      <span>Loading bridge state</span>
    </div>

    <v-row dense tag="section" aria-label="Bridge summary">
      <v-col v-for="item in summaryItems" :key="item.id" cols="12" sm="6" lg="3">
        <StatusSummaryCard :item="item" />
      </v-col>
    </v-row>

    <v-card class="panel-card">
      <v-card-item>
        <v-card-title>Next Action</v-card-title>
      </v-card-item>
      <v-card-text>
        <div class="next-action">
          <div>
            <v-chip class="dashboard-action-chip" size="small" :color="toneColor(nextAction.tone)">
              {{ nextAction.tone === 'success' ? 'Ready' : 'Attention' }}
            </v-chip>
            <strong>{{ nextAction.title }}</strong>
            <p>{{ nextAction.detail }}</p>
          </div>
          <div class="dashboard-action-side">
            <v-avatar :color="toneColor(nextAction.tone)" variant="tonal" size="64">
              <component :is="nextActionIcon" :size="30" />
            </v-avatar>
            <v-btn v-if="nextAction.target" color="primary" variant="flat" @click="navigateToAction">
              <template #prepend>
                <ArrowRight :size="17" />
              </template>
              Open
            </v-btn>
          </div>
        </div>
      </v-card-text>
    </v-card>

    <v-card class="panel-card">
      <v-card-item>
        <v-card-title>Runtime Details</v-card-title>
      </v-card-item>
      <v-card-text>
        <div class="dashboard-runtime-grid">
          <div v-for="(column, index) in runtimeColumns" :key="index" class="dashboard-runtime-column">
            <div v-for="item in column" :key="item.label">
              <span>{{ item.label }}</span>
              <strong>{{ item.value }}</strong>
            </div>
          </div>
        </div>
      </v-card-text>
    </v-card>
  </div>
</template>

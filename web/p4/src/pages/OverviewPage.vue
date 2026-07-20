<script setup>
import { computed, ref } from 'vue'
import { useI18n } from 'vue-i18n'
import { ArrowRight, CircleAlert, CircleCheck } from '@lucide/vue'
import BridgeStatusList from '../components/ui/BridgeStatusList.vue'
import PageHeader from '../components/ui/PageHeader.vue'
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
  uiMode: {
    type: String,
    default: 'standard',
  },
  loading: {
    type: Boolean,
    default: false,
  },
})

const emit = defineEmits({
  navigate: (id) => typeof id === 'string' && id.length > 0,
})

const { t } = useI18n({ useScope: 'global' })
const runtimePanels = ref(null)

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
  statusItems,
} = useBridgeStatus(props)

const advancedMode = computed(() => props.uiMode !== 'standard')
const nextAction = computed(() => {
  if (setupRequired.value) {
    return {
      title: t('dashboard.next.setup.title'),
      detail: t('dashboard.next.setup.detail'),
      target: 'setup',
      tone: 'warning',
    }
  }

  if (!haConnected.value) {
    return {
      title: haConfigured.value ? t('dashboard.next.ha.check') : t('dashboard.next.ha.configure'),
      detail: props.health?.ha ?? t('dashboard.next.ha.detail'),
      target: 'setup',
      tone: 'warning',
    }
  }

  if (h2RestartPending.value) {
    return {
      title: t('dashboard.next.restart.title'),
      detail: t('dashboard.next.restart.detail'),
      target: 'connections',
      tone: 'warning',
    }
  }

  if (!h2Reachable.value) {
    return {
      title: t('dashboard.next.h2.title'),
      detail: props.h2Status?.message ?? t('dashboard.next.h2.detail'),
      target: 'connections',
      tone: 'warning',
    }
  }

  if (mappings.value.length === 0) {
    return {
      title: t('dashboard.next.mappings.title'),
      detail: t('dashboard.next.mappings.detail'),
      target: 'mappings',
      tone: 'warning',
    }
  }

  if (!zigbeeConnected.value) {
    return {
      title: t('dashboard.next.zigbee.title'),
      detail: zigbeeStatusLabel.value,
      target: 'connections',
      tone: 'warning',
    }
  }

  return {
    title: t('dashboard.next.ready.title'),
    detail: t('dashboard.next.ready.detail'),
    target: '',
    tone: 'success',
  }
})

const runtimeItems = computed(() => [
  { label: t('dashboard.runtime.p4Firmware'), value: p4Version.value },
  { label: t('dashboard.runtime.p4Build'), value: props.health?.build?.compact ?? props.health?.build?.timestamp ?? '-' },
  { label: t('dashboard.runtime.h2Transport'), value: props.h2Link?.transport ?? props.health?.h2LinkTransport ?? '-' },
  { label: t('dashboard.runtime.h2Firmware'), value: h2Version.value },
  { label: t('dashboard.runtime.haToken'), value: haConfigured.value ? t('dashboard.runtime.configured') : t('dashboard.runtime.missing') },
  { label: t('dashboard.runtime.otaState'), value: props.ota?.state ?? '-' },
])
const nextActionIcon = computed(() => (nextAction.value.tone === 'success' ? CircleCheck : CircleAlert))

function navigateToAction() {
  if (nextAction.value.target) {
    emit('navigate', nextAction.value.target)
  }
}
</script>

<template>
  <div class="d-flex flex-column ga-6">
    <PageHeader :title="t('dashboard.title')" :subtitle="t('dashboard.subtitle')" />

    <v-skeleton-loader
      v-if="loading && !health && !config"
      type="list-item-avatar-two-line@4"
      :aria-label="t('dashboard.loading')"
    />

    <v-card v-else>
      <v-card-item>
        <v-card-title>{{ t('dashboard.bridgeStatus') }}</v-card-title>
      </v-card-item>
      <BridgeStatusList :items="statusItems" :aria-label="t('dashboard.bridgeStatus')" />
    </v-card>

    <v-card>
      <v-card-item>
        <template #prepend>
          <v-avatar :color="toneColor(nextAction.tone)" variant="tonal" size="48">
            <component :is="nextActionIcon" :size="24" />
          </v-avatar>
        </template>
        <div class="text-overline">{{ t('dashboard.next.label') }}</div>
        <v-card-title>{{ nextAction.title }}</v-card-title>
        <v-card-subtitle>{{ nextAction.detail }}</v-card-subtitle>
      </v-card-item>
      <v-card-actions v-if="nextAction.target" class="px-4 pb-4">
        <v-spacer />
        <v-btn color="primary" variant="flat" @click="navigateToAction">
          <template #prepend>
            <ArrowRight :size="17" />
          </template>
          {{ t('dashboard.next.open') }}
        </v-btn>
      </v-card-actions>
    </v-card>

    <v-expansion-panels v-if="advancedMode" v-model="runtimePanels" variant="accordion">
      <v-expansion-panel>
        <v-expansion-panel-title>{{ t('dashboard.runtime.title') }}</v-expansion-panel-title>
        <v-expansion-panel-text>
          <v-table density="compact">
            <tbody>
              <tr v-for="item in runtimeItems" :key="item.label">
                <th scope="row">{{ item.label }}</th>
                <td>{{ item.value }}</td>
              </tr>
            </tbody>
          </v-table>
        </v-expansion-panel-text>
      </v-expansion-panel>
    </v-expansion-panels>
  </div>
</template>

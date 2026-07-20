<script setup>
import { computed } from 'vue'
import { toneColor } from '../../utils/vuetifyTone'

const props = defineProps({
  item: {
    type: Object,
    required: true,
  },
})

const statusColor = computed(() => `rgb(var(--v-theme-${toneColor(props.item.tone)}))`)
const progress = computed(() => Math.min(100, Math.max(0, Number(props.item.progress) || 0)))
</script>

<template>
  <v-card
    tag="article"
    class="dashboard-summary-card"
    :aria-label="`${item.label}: ${item.value}`"
    :style="{
      '--dashboard-status-color': statusColor,
      '--dashboard-progress': `${progress}%`,
    }"
  >
    <div class="dashboard-summary-card__header">
      <div class="dashboard-summary-card__copy">
        <span>{{ item.label }}</span>
        <strong>{{ item.value }}</strong>
        <small>{{ item.detail }}</small>
      </div>
      <component :is="item.icon" v-if="item.icon" class="dashboard-summary-card__icon" :size="34" aria-hidden="true" />
    </div>

    <div class="dashboard-summary-card__bar" aria-hidden="true">
      <span></span>
    </div>

    <div class="dashboard-summary-card__status">
      <span aria-hidden="true"></span>
      <strong>{{ item.status }}</strong>
    </div>
  </v-card>
</template>

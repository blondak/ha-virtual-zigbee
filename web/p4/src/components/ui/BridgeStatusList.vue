<script setup>
import { toneColor } from '../../utils/vuetifyTone'

defineProps({
  items: {
    type: Array,
    default: () => [],
  },
  ariaLabel: {
    type: String,
    required: true,
  },
})
</script>

<template>
  <v-list :aria-label="ariaLabel" lines="two">
    <template v-for="(item, index) in items" :key="item.id">
      <v-list-item :aria-label="`${item.label}: ${item.value}`" :title="item.label" :subtitle="item.detail">
        <template #prepend>
          <v-avatar :color="toneColor(item.tone)" variant="tonal" size="40">
            <component :is="item.icon" v-if="item.icon" :size="21" aria-hidden="true" />
          </v-avatar>
        </template>
        <template #append>
          <v-chip :color="toneColor(item.tone)" size="small" variant="tonal">
            {{ item.value }}
          </v-chip>
        </template>
      </v-list-item>
      <v-divider v-if="index < items.length - 1" inset />
    </template>
  </v-list>
</template>

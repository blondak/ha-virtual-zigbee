<script setup>
import { computed } from 'vue'

const props = defineProps({
  label: {
    type: String,
    required: true,
  },
  tone: {
    type: String,
    default: 'neutral',
  },
})

const chipColor = computed(() => {
  if (props.tone === 'success') {
    return 'success'
  }
  if (props.tone === 'warning') {
    return 'warning'
  }
  if (props.tone === 'danger' || props.tone === 'error') {
    return 'error'
  }
  return undefined
})
</script>

<template>
  <v-chip class="status-badge" :class="`status-badge--${tone}`" :color="chipColor" size="small">
    <span class="status-badge__dot" aria-hidden="true"></span>
    {{ label }}
  </v-chip>
</template>

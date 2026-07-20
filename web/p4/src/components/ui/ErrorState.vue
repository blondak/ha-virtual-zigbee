<script setup>
import { AlertTriangle } from '@lucide/vue'

defineProps({
  title: {
    type: String,
    default: 'Error',
  },
  message: {
    type: String,
    required: true,
  },
})
</script>

<template>
  <v-alert class="state-block state-block--error" type="error" variant="tonal" :icon="false" role="alert">
    <template #prepend>
      <AlertTriangle :size="22" aria-hidden="true" />
    </template>
    <div>
      <strong>{{ title }}</strong>
      <p>{{ message }}</p>
    </div>
  </v-alert>
</template>

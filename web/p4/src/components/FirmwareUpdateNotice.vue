<script setup>
import { RefreshCcw } from '@lucide/vue'

defineProps({
  currentVersion: {
    type: String,
    required: true,
  },
  detectedVersion: {
    type: String,
    required: true,
  },
})

defineEmits(['reload'])
</script>

<template>
  <section class="update-notice" role="status" aria-live="polite">
    <div>
      <strong>New firmware is running</strong>
      <p>UI was loaded from {{ currentVersion }}, device now reports {{ detectedVersion }}.</p>
    </div>
    <v-btn color="primary" variant="flat" @click="$emit('reload')">
      <template #prepend>
        <RefreshCcw :size="17" />
      </template>
      Reload UI
    </v-btn>
  </section>
</template>

<script setup>
import { RefreshCcw } from '@lucide/vue'
import BaseButton from './ui/BaseButton.vue'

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
    <BaseButton variant="primary" @click="$emit('reload')">
      <template #icon>
        <RefreshCcw :size="17" />
      </template>
      Reload UI
    </BaseButton>
  </section>
</template>

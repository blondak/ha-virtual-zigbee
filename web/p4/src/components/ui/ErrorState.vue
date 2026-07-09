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
  <div class="state-block state-block--error" role="alert">
    <AlertTriangle :size="22" aria-hidden="true" />
    <div>
      <strong>{{ title }}</strong>
      <p>{{ message }}</p>
    </div>
  </div>
</template>

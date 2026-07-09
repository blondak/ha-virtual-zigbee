<script setup>
import { LoaderCircle } from '@lucide/vue'

defineProps({
  label: {
    type: String,
    default: 'Loading',
  },
})
</script>

<template>
  <div class="state-block state-block--loading" role="status" aria-live="polite">
    <LoaderCircle :size="22" class="state-block__spinner" aria-hidden="true" />
    <span>{{ label }}</span>
  </div>
</template>

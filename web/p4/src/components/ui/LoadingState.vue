<script setup>
defineProps({
  label: {
    type: String,
    default: 'Loading',
  },
})
</script>

<template>
  <div class="state-block state-block--loading" role="status" aria-live="polite">
    <v-progress-circular class="state-block__spinner" color="primary" indeterminate size="22" width="3" aria-hidden="true" />
    <span>{{ label }}</span>
  </div>
</template>

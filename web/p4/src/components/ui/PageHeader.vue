<script setup>
defineProps({
  title: {
    type: String,
    required: true,
  },
  subtitle: {
    type: String,
    default: '',
  },
})
</script>

<template>
  <header class="d-flex flex-column flex-sm-row align-sm-center justify-space-between ga-4 py-2">
    <div>
      <h1 class="text-h4">{{ title }}</h1>
      <p v-if="subtitle" class="text-body-1 text-medium-emphasis mt-2">{{ subtitle }}</p>
    </div>
    <div v-if="$slots.actions" class="d-flex flex-wrap align-center ga-2">
      <slot name="actions" />
    </div>
  </header>
</template>

<script setup>
defineProps({
  title: {
    type: String,
    default: 'No data',
  },
  message: {
    type: String,
    default: '',
  },
})
</script>

<template>
  <div class="state-block state-block--empty">
    <strong>{{ title }}</strong>
    <p v-if="message">{{ message }}</p>
  </div>
</template>

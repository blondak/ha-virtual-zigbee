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
  <v-alert class="state-block state-block--empty" type="info" variant="tonal" :icon="false">
    <strong>{{ title }}</strong>
    <p v-if="message">{{ message }}</p>
  </v-alert>
</template>

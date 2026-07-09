<script setup>
defineProps({
  value: {
    type: [Object, Array, String, Number, Boolean],
    default: null,
  },
  emptyText: {
    type: String,
    default: 'No data',
  },
})

function formatJson(value, emptyText) {
  if (value === null || value === undefined || value === '') {
    return emptyText
  }

  return typeof value === 'string' ? value : JSON.stringify(value, null, 2)
}
</script>

<template>
  <pre class="json-block" tabindex="0">{{ formatJson(value, emptyText) }}</pre>
</template>

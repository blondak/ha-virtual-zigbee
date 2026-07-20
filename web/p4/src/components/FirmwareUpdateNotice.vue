<script setup>
import { RefreshCcw } from '@lucide/vue'
import { useI18n } from 'vue-i18n'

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
const { t } = useI18n({ useScope: 'global' })
</script>

<template>
  <v-alert
    :title="t('firmwareNotice.title')"
    :text="t('firmwareNotice.detail', { currentVersion, detectedVersion })"
    type="info"
    variant="tonal"
    role="status"
    aria-live="polite"
  >
    <template #append>
      <v-btn color="primary" variant="flat" @click="$emit('reload')">
        <template #prepend>
          <RefreshCcw :size="17" />
        </template>
        {{ t('firmwareNotice.reload') }}
      </v-btn>
    </template>
  </v-alert>
</template>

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
  <section class="update-notice" role="status" aria-live="polite">
    <div>
      <strong>{{ t('firmwareNotice.title') }}</strong>
      <p>{{ t('firmwareNotice.detail', { currentVersion, detectedVersion }) }}</p>
    </div>
    <v-btn color="primary" variant="flat" @click="$emit('reload')">
      <template #prepend>
        <RefreshCcw :size="17" />
      </template>
      {{ t('firmwareNotice.reload') }}
    </v-btn>
  </section>
</template>

<script setup>
import { X } from '@lucide/vue'
import { useI18n } from 'vue-i18n'
import { useSnackbar } from '../composables/useSnackbar'

const { t } = useI18n({ useScope: 'global' })
const { visible, message, color, timeout, instance, closeSnackbar } = useSnackbar()
</script>

<template>
  <v-snackbar
    :key="instance"
    :model-value="visible"
    :color="color"
    :timeout="timeout"
    location="bottom end"
    role="status"
    @update:model-value="!$event && closeSnackbar()"
  >
    {{ message }}
    <template #actions>
      <v-btn icon :aria-label="t('common.close')" :title="t('common.close')" @click="closeSnackbar">
        <X :size="18" />
      </v-btn>
    </template>
  </v-snackbar>
</template>

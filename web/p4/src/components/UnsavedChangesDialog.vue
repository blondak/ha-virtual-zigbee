<script setup>
import { computed } from 'vue'
import { useI18n } from 'vue-i18n'

const props = defineProps({
  modelValue: {
    type: Boolean,
    default: false,
  },
  labels: {
    type: Array,
    default: () => [],
  },
})

defineEmits(['cancel', 'discard'])

const { t } = useI18n({ useScope: 'global' })
const formList = computed(() => props.labels.join(', '))
</script>

<template>
  <v-dialog
    :model-value="modelValue"
    max-width="480"
    aria-labelledby="unsaved-changes-title"
    aria-describedby="unsaved-changes-message"
    persistent
  >
    <v-card>
      <v-card-title id="unsaved-changes-title">{{ t('unsaved.title') }}</v-card-title>
      <v-card-text>
        <p id="unsaved-changes-message">{{ t('unsaved.message') }}</p>
        <p v-if="formList" class="text-medium-emphasis mt-3">{{ formList }}</p>
      </v-card-text>
      <v-card-actions>
        <v-spacer />
        <v-btn variant="text" @click="$emit('cancel')">{{ t('unsaved.stay') }}</v-btn>
        <v-btn color="error" variant="flat" @click="$emit('discard')">{{ t('unsaved.discardAndContinue') }}</v-btn>
      </v-card-actions>
    </v-card>
  </v-dialog>
</template>

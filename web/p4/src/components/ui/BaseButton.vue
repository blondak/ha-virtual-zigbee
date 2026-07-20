<script setup>
import { computed, useAttrs } from 'vue'

defineOptions({
  inheritAttrs: false,
})

const props = defineProps({
  variant: {
    type: String,
    default: 'secondary',
  },
  size: {
    type: String,
    default: 'md',
  },
  type: {
    type: String,
    default: 'button',
  },
  block: {
    type: Boolean,
    default: false,
  },
  loading: {
    type: Boolean,
    default: false,
  },
  ariaLabel: {
    type: String,
    default: '',
  },
})

const attrs = useAttrs()

const vuetifyVariant = computed(() => {
  if (props.variant === 'primary') {
    return 'flat'
  }
  if (props.variant === 'ghost') {
    return 'text'
  }
  return 'outlined'
})

const vuetifyColor = computed(() => {
  if (props.variant === 'primary') {
    return 'primary'
  }
  return undefined
})

const vuetifySize = computed(() => (props.size === 'sm' ? 'small' : 'default'))
const iconOnly = computed(() => props.size === 'icon')
const resolvedAriaLabel = computed(() => props.ariaLabel || attrs['aria-label'] || undefined)

function attrIsTruthy(value) {
  return value === '' || value === true || value === 'true'
}

const disabled = computed(() => props.loading || attrIsTruthy(attrs.disabled))
</script>

<template>
  <v-btn
    v-bind="$attrs"
    class="base-button"
    :class="[
      `base-button--${variant}`,
      `base-button--${size}`,
      { 'base-button--block': block, 'is-loading': loading },
    ]"
    :type="type"
    :variant="vuetifyVariant"
    :color="vuetifyColor"
    :size="vuetifySize"
    :icon="iconOnly"
    :block="block"
    :loading="loading"
    :disabled="disabled"
    :aria-label="resolvedAriaLabel"
    :aria-busy="loading ? 'true' : undefined"
  >
    <span v-if="$slots.icon" class="base-button__icon" aria-hidden="true">
      <slot name="icon" />
    </span>
    <span v-if="$slots.default" class="base-button__label">
      <slot />
    </span>
  </v-btn>
</template>

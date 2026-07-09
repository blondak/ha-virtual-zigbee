<script setup>
defineOptions({
  inheritAttrs: false,
})

defineProps({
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
</script>

<template>
  <button
    class="base-button"
    :class="[
      `base-button--${variant}`,
      `base-button--${size}`,
      { 'base-button--block': block, 'is-loading': loading },
    ]"
    :type="type"
    :aria-label="ariaLabel || undefined"
    :aria-busy="loading ? 'true' : undefined"
    v-bind="$attrs"
  >
    <span v-if="$slots.icon" class="base-button__icon" aria-hidden="true">
      <slot name="icon" />
    </span>
    <span v-if="$slots.default" class="base-button__label">
      <slot />
    </span>
  </button>
</template>

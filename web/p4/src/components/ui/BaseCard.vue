<script setup>
defineProps({
  title: {
    type: String,
    default: '',
  },
  subtitle: {
    type: String,
    default: '',
  },
  tone: {
    type: String,
    default: 'default',
  },
  compact: {
    type: Boolean,
    default: false,
  },
})
</script>

<template>
  <v-card tag="section" class="base-card" :class="[`base-card--${tone}`, { 'base-card--compact': compact }]" elevation="0">
    <header v-if="title || subtitle || $slots.actions" class="base-card__header">
      <div class="base-card__heading">
        <h2 v-if="title">{{ title }}</h2>
        <p v-if="subtitle">{{ subtitle }}</p>
      </div>
      <div v-if="$slots.actions" class="base-card__actions">
        <slot name="actions" />
      </div>
    </header>
    <slot />
  </v-card>
</template>

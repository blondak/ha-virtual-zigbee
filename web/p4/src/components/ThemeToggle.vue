<script setup>
import { Check, Monitor, Moon, Sun } from '@lucide/vue'
import { computed } from 'vue'
import { useTheme } from '../composables/useTheme'

const { isDark, themeMode, setTheme } = useTheme()

const themeOptions = [
  { id: 'auto', label: 'Auto', icon: Monitor },
  { id: 'light', label: 'Light', icon: Sun },
  { id: 'dark', label: 'Dark', icon: Moon },
]

const activeIcon = computed(() => {
  if (themeMode.value === 'auto') {
    return Monitor
  }
  return isDark.value ? Moon : Sun
})

const label = computed(() => `Theme: ${themeOptions.find((option) => option.id === themeMode.value)?.label ?? 'Auto'}`)
</script>

<template>
  <v-menu location="bottom end">
    <template #activator="{ props }">
      <v-btn v-bind="props" variant="text" icon :aria-label="label" :title="label">
        <component :is="activeIcon" :size="18" />
      </v-btn>
    </template>

    <v-list class="theme-menu" min-width="172" bg-color="surface" aria-label="Theme mode">
      <v-list-item
        v-for="option in themeOptions"
        :key="option.id"
        :active="themeMode === option.id"
        :aria-current="themeMode === option.id ? 'true' : undefined"
        @click="setTheme(option.id)"
      >
        <template #prepend>
          <component :is="option.icon" :size="18" />
        </template>
        <v-list-item-title>{{ option.label }}</v-list-item-title>
        <template v-if="themeMode === option.id" #append>
          <Check :size="17" />
        </template>
      </v-list-item>
    </v-list>
  </v-menu>
</template>

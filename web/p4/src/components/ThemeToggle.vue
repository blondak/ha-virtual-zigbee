<script setup>
import { Check, Monitor, Moon, Sun } from '@lucide/vue'
import { computed } from 'vue'
import { useI18n } from 'vue-i18n'
import { useTheme } from '../composables/useTheme'

const { isDark, themeMode, setTheme } = useTheme()
const { t } = useI18n({ useScope: 'global' })

const themeOptions = [
  { id: 'auto', labelKey: 'theme.auto', icon: Monitor },
  { id: 'light', labelKey: 'theme.light', icon: Sun },
  { id: 'dark', labelKey: 'theme.dark', icon: Moon },
]

const activeIcon = computed(() => {
  if (themeMode.value === 'auto') {
    return Monitor
  }
  return isDark.value ? Moon : Sun
})

const activeThemeLabel = computed(() => t(themeOptions.find((option) => option.id === themeMode.value)?.labelKey || 'theme.auto'))
const label = computed(() => t('theme.label', { mode: activeThemeLabel.value }))
</script>

<template>
  <v-menu location="bottom end">
    <template #activator="{ props }">
      <v-btn v-bind="props" variant="text" icon :aria-label="label" :title="label">
        <component :is="activeIcon" :size="18" />
      </v-btn>
    </template>

    <v-list class="theme-menu" min-width="172" bg-color="surface" :aria-label="t('theme.menu')">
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
        <v-list-item-title>{{ t(option.labelKey) }}</v-list-item-title>
        <template v-if="themeMode === option.id" #append>
          <Check :size="17" />
        </template>
      </v-list-item>
    </v-list>
  </v-menu>
</template>

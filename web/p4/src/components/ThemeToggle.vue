<script setup>
import { Moon, Sun } from '@lucide/vue'
import { computed } from 'vue'
import { useTheme } from '../composables/useTheme'
import BaseButton from './ui/BaseButton.vue'

const { isDark, toggleTheme } = useTheme()
const label = computed(() => (isDark.value ? 'Switch to light mode' : 'Switch to dark mode'))
</script>

<template>
  <BaseButton variant="ghost" size="icon" :aria-label="label" :title="label" @click="toggleTheme">
    <template #icon>
      <Sun v-if="isDark" :size="18" />
      <Moon v-else :size="18" />
    </template>
  </BaseButton>
</template>

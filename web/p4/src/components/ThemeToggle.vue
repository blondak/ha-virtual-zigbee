<script setup>
import { Moon, Sun } from '@lucide/vue'
import { computed } from 'vue'
import { useTheme } from '../composables/useTheme'

const { isDark, toggleTheme } = useTheme()
const label = computed(() => (isDark.value ? 'Switch to light mode' : 'Switch to dark mode'))
</script>

<template>
  <v-btn variant="text" icon :aria-label="label" :title="label" @click="toggleTheme">
    <Sun v-if="isDark" :size="18" />
    <Moon v-else :size="18" />
  </v-btn>
</template>

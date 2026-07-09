<script setup>
import { LogOut, Menu, PanelLeftClose, PanelLeftOpen, RefreshCcw } from '@lucide/vue'
import { computed } from 'vue'
import BaseButton from './ui/BaseButton.vue'
import ThemeToggle from './ThemeToggle.vue'

const props = defineProps({
  title: {
    type: String,
    required: true,
  },
  subtitle: {
    type: String,
    default: '',
  },
  sidebarCollapsed: {
    type: Boolean,
    default: false,
  },
  loading: {
    type: Boolean,
    default: false,
  },
  uiMode: {
    type: String,
    default: 'standard',
  },
  showLogout: {
    type: Boolean,
    default: false,
  },
})

defineEmits(['refresh', 'toggleSidebar', 'openMobileMenu', 'changeUiMode', 'logout'])

const sidebarLabel = computed(() => (props.sidebarCollapsed ? 'Expand sidebar' : 'Collapse sidebar'))

const uiModes = [
  { id: 'standard', label: 'Standard' },
  { id: 'advanced', label: 'Advanced' },
  { id: 'debug', label: 'Debug' },
]
</script>

<template>
  <header class="topbar">
    <div class="topbar__leading">
      <BaseButton class="mobile-only" variant="ghost" size="icon" aria-label="Open menu" @click="$emit('openMobileMenu')">
        <template #icon>
          <Menu :size="20" />
        </template>
      </BaseButton>

      <BaseButton
        class="desktop-only"
        variant="ghost"
        size="icon"
        :aria-label="sidebarLabel"
        :title="sidebarLabel"
        @click="$emit('toggleSidebar')"
      >
        <template #icon>
          <PanelLeftOpen v-if="sidebarCollapsed" :size="19" />
          <PanelLeftClose v-else :size="19" />
        </template>
      </BaseButton>

      <div class="topbar__title">
        <span>TaHoma + Home Assistant</span>
        <h1>{{ title }}</h1>
        <p v-if="subtitle">{{ subtitle }}</p>
      </div>
    </div>

    <div class="topbar__actions">
      <div class="ui-mode-switcher" role="radiogroup" aria-label="UI mode">
        <button
          v-for="mode in uiModes"
          :key="mode.id"
          class="ui-mode-switcher__button"
          :class="{ 'is-active': uiMode === mode.id }"
          type="button"
          role="radio"
          :aria-checked="uiMode === mode.id"
          @click="$emit('changeUiMode', mode.id)"
        >
          {{ mode.label }}
        </button>
      </div>
      <ThemeToggle />
      <BaseButton
        v-if="showLogout"
        variant="ghost"
        size="icon"
        aria-label="Sign out"
        title="Sign out"
        @click="$emit('logout')"
      >
        <template #icon>
          <LogOut :size="17" />
        </template>
      </BaseButton>
      <BaseButton variant="secondary" :loading="loading" :disabled="loading" @click="$emit('refresh')">
        <template #icon>
          <RefreshCcw :size="17" :class="{ 'is-spinning': loading }" />
        </template>
        Refresh
      </BaseButton>
    </div>
  </header>
</template>

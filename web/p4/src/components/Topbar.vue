<script setup>
import { LogOut, Menu, PanelLeftClose, PanelLeftOpen, RefreshCcw } from '@lucide/vue'
import { computed } from 'vue'
import { useDisplay } from 'vuetify'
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

const emit = defineEmits(['refresh', 'toggleSidebar', 'openMobileMenu', 'changeUiMode', 'logout'])

const { xs } = useDisplay()
const sidebarLabel = computed(() => (props.sidebarCollapsed ? 'Expand sidebar' : 'Collapse sidebar'))
const appBarHeight = computed(() => (xs.value ? 114 : 76))

const uiModes = [
  { id: 'standard', label: 'Standard' },
  { id: 'advanced', label: 'Advanced' },
  { id: 'debug', label: 'Debug' },
]

function changeUiMode(mode) {
  if (mode) {
    emit('changeUiMode', mode)
  }
}
</script>

<template>
  <v-app-bar class="topbar" :height="appBarHeight" flat tag="header">
    <div class="topbar__leading">
      <v-btn class="mobile-only" variant="text" icon aria-label="Open menu" @click="$emit('openMobileMenu')">
        <Menu :size="20" />
      </v-btn>

      <v-btn
        class="desktop-only"
        variant="text"
        icon
        :aria-label="sidebarLabel"
        :title="sidebarLabel"
        @click="$emit('toggleSidebar')"
      >
        <PanelLeftOpen v-if="sidebarCollapsed" :size="19" />
        <PanelLeftClose v-else :size="19" />
      </v-btn>

      <div class="topbar__title">
        <span>TaHoma + Home Assistant</span>
        <h1>{{ title }}</h1>
        <p v-if="subtitle">{{ subtitle }}</p>
      </div>
    </div>

    <template #append>
      <div class="topbar__actions">
        <v-btn-toggle
          class="ui-mode-switcher"
          :model-value="uiMode"
          mandatory
          selected-class="is-active"
          variant="text"
          density="compact"
          aria-label="UI mode"
          @update:model-value="changeUiMode"
        >
          <v-btn
            v-for="mode in uiModes"
            :key="mode.id"
            class="ui-mode-switcher__button"
            type="button"
            :value="mode.id"
            size="small"
          >
            {{ mode.label }}
          </v-btn>
        </v-btn-toggle>
        <ThemeToggle />
        <v-btn
          v-if="showLogout"
          variant="text"
          icon
          aria-label="Sign out"
          title="Sign out"
          @click="$emit('logout')"
        >
          <LogOut :size="17" />
        </v-btn>
        <v-btn variant="outlined" :loading="loading" :disabled="loading" @click="$emit('refresh')">
          <template #prepend>
            <RefreshCcw :size="17" :class="{ 'is-spinning': loading }" />
          </template>
          Refresh
        </v-btn>
      </div>
    </template>
  </v-app-bar>
</template>

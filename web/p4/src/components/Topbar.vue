<script setup>
import { ChevronDown, Cpu, LogOut, Menu, RefreshCcw, SlidersHorizontal, UserCircle } from '@lucide/vue'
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

const { mdAndDown, smAndDown, xs } = useDisplay()
const menuLabel = computed(() => (mdAndDown.value ? 'Open menu' : props.sidebarCollapsed ? 'Expand sidebar' : 'Collapse sidebar'))
const appBarHeight = computed(() => (xs.value ? 112 : 64))
const showLabels = computed(() => !smAndDown.value)

const uiModes = [
  { id: 'standard', label: 'Standard' },
  { id: 'advanced', label: 'Advanced' },
  { id: 'debug', label: 'Debug' },
]
const currentUiMode = computed(() => uiModes.find((mode) => mode.id === props.uiMode) ?? uiModes[0])
const uiModeLabel = computed(() => `UI level: ${currentUiMode.value.label}`)
const refreshLabel = computed(() => (props.loading ? 'Refreshing' : 'Refresh'))

function changeUiMode(mode) {
  if (mode) {
    emit('changeUiMode', mode)
  }
}

function toggleMenu() {
  emit(mdAndDown.value ? 'openMobileMenu' : 'toggleSidebar')
}
</script>

<template>
  <v-app-bar class="topbar" color="primary" :height="appBarHeight" name="topbar" order="0" tag="header">
    <div class="topbar__leading">
      <v-btn variant="text" icon :aria-label="menuLabel" :title="menuLabel" @click="toggleMenu">
        <Menu :size="20" />
      </v-btn>

      <div class="topbar__brand">
        <v-avatar color="surface" size="40">
          <Cpu :size="22" />
        </v-avatar>
        <span v-if="showLabels">Zigbee Mirror</span>
      </div>

      <span class="topbar__context desktop-only">{{ title }}</span>
    </div>

    <template #append>
      <div class="topbar__actions">
        <v-menu location="bottom end">
          <template #activator="{ props: menuProps }">
            <v-btn v-bind="menuProps" variant="text" :icon="!showLabels" :aria-label="uiModeLabel" :title="uiModeLabel">
              <SlidersHorizontal :size="18" />
              <span v-if="showLabels">Level: {{ currentUiMode.label }}</span>
              <ChevronDown v-if="showLabels" :size="16" />
            </v-btn>
          </template>
          <v-list density="compact" nav aria-label="UI mode">
            <v-list-item
              v-for="mode in uiModes"
              :key="mode.id"
              :active="mode.id === uiMode"
              :title="mode.label"
              :value="mode.id"
              color="primary"
              @click="changeUiMode(mode.id)"
            />
          </v-list>
        </v-menu>
        <ThemeToggle />

        <v-menu v-if="showLogout" location="bottom end">
          <template #activator="{ props: menuProps }">
            <v-btn v-bind="menuProps" variant="text" :icon="!showLabels" aria-label="Admin menu" title="Admin menu">
              <UserCircle :size="19" />
              <span v-if="showLabels">Admin</span>
              <ChevronDown v-if="showLabels" :size="16" />
            </v-btn>
          </template>
          <v-list>
            <v-list-item title="Sign out" @click="$emit('logout')">
              <template #prepend>
                <LogOut :size="18" />
              </template>
            </v-list-item>
          </v-list>
        </v-menu>

        <v-btn
          variant="text"
          :icon="!showLabels"
          :loading="loading"
          :disabled="loading"
          :aria-label="refreshLabel"
          :title="refreshLabel"
          @click="$emit('refresh')"
        >
          <RefreshCcw :size="17" :class="{ 'is-spinning': loading }" />
          <span v-if="showLabels">Refresh</span>
        </v-btn>
      </div>
    </template>
  </v-app-bar>
</template>

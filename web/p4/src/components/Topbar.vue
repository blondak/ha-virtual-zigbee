<script setup>
import { Cpu, Menu } from '@lucide/vue'
import { computed } from 'vue'
import { useI18n } from 'vue-i18n'
import { useDisplay } from 'vuetify'
import PreferencesMenu from './PreferencesMenu.vue'

const props = defineProps({
  sidebarCollapsed: {
    type: Boolean,
    default: false,
  },
  showLogout: {
    type: Boolean,
    default: false,
  },
})

const emit = defineEmits(['toggleSidebar', 'openMobileMenu', 'logout'])

const { mdAndDown, smAndDown } = useDisplay()
const { t } = useI18n({ useScope: 'global' })
const menuLabel = computed(() => t(mdAndDown.value ? 'common.openMenu' : props.sidebarCollapsed ? 'common.expandSidebar' : 'common.collapseSidebar'))
const showLabels = computed(() => !smAndDown.value)

function toggleMenu() {
  emit(mdAndDown.value ? 'openMobileMenu' : 'toggleSidebar')
}
</script>

<template>
  <v-app-bar class="topbar" color="primary" height="64" name="topbar" order="0" tag="header">
    <v-app-bar-nav-icon :aria-label="menuLabel" :title="menuLabel" @click="toggleMenu">
      <Menu :size="20" />
    </v-app-bar-nav-icon>

    <v-avatar color="surface" size="36" class="ml-2">
      <Cpu :size="20" />
    </v-avatar>
    <v-app-bar-title v-if="showLabels" class="ml-3">{{ t('app.name') }}</v-app-bar-title>

    <template #append>
      <PreferencesMenu :show-label="showLabels" :show-logout="showLogout" @logout="$emit('logout')" />
    </template>
  </v-app-bar>
</template>

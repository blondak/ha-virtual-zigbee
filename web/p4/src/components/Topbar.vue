<script setup>
import { Cpu, Menu } from '@lucide/vue'
import { computed } from 'vue'
import { useI18n } from 'vue-i18n'
import { useDisplay } from 'vuetify'
import PreferencesMenu from './PreferencesMenu.vue'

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
  showLogout: {
    type: Boolean,
    default: false,
  },
})

const emit = defineEmits(['toggleSidebar', 'openMobileMenu', 'logout'])

const { mdAndDown, smAndDown, xs } = useDisplay()
const { t } = useI18n({ useScope: 'global' })
const menuLabel = computed(() => t(mdAndDown.value ? 'common.openMenu' : props.sidebarCollapsed ? 'common.expandSidebar' : 'common.collapseSidebar'))
const appBarHeight = computed(() => (xs.value ? 112 : 64))
const showLabels = computed(() => !smAndDown.value)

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
        <span v-if="showLabels">{{ t('app.name') }}</span>
      </div>

      <span class="topbar__context desktop-only">{{ title }}</span>
    </div>

    <template #append>
      <div class="topbar__actions">
        <PreferencesMenu :show-label="showLabels" :show-logout="showLogout" @logout="$emit('logout')" />
      </div>
    </template>
  </v-app-bar>
</template>

<script setup>
import { computed, ref } from 'vue'
import { useI18n } from 'vue-i18n'
import { findNavigationItem } from '../navigation'
import Sidebar from '../components/Sidebar.vue'
import Topbar from '../components/Topbar.vue'

const props = defineProps({
  navigationItems: {
    type: Array,
    required: true,
  },
  activeId: {
    type: String,
    required: true,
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

const emit = defineEmits(['navigate', 'refresh', 'changeUiMode', 'logout'])
const { t } = useI18n({ useScope: 'global' })

const sidebarCollapsed = ref(false)
const mobileMenuOpen = ref(false)
const activeItem = computed(() => findNavigationItem(props.activeId, props.navigationItems))
const activeTitle = computed(() => t(activeItem.value.labelKey || activeItem.value.label))

function navigate(id) {
  emit('navigate', id)
  mobileMenuOpen.value = false
}
</script>

<template>
  <v-layout class="app-shell" :class="{ 'is-sidebar-collapsed': sidebarCollapsed }">
    <Topbar
      :title="activeTitle"
      :subtitle="t('app.subtitle')"
      :sidebar-collapsed="sidebarCollapsed"
      :loading="loading"
      :ui-mode="uiMode"
      :show-logout="showLogout"
      @refresh="$emit('refresh')"
      @toggle-sidebar="sidebarCollapsed = !sidebarCollapsed"
      @open-mobile-menu="mobileMenuOpen = true"
      @change-ui-mode="$emit('changeUiMode', $event)"
      @logout="$emit('logout')"
    />

    <Sidebar
      :items="navigationItems"
      :active-id="activeId"
      :collapsed="sidebarCollapsed"
      :mobile-open="mobileMenuOpen"
      @navigate="navigate"
      @toggle-collapsed="sidebarCollapsed = !sidebarCollapsed"
      @close-mobile="mobileMenuOpen = false"
    />

    <v-main class="app-shell__body">
      <v-container id="main-content" tag="main" class="app-main" fluid tabindex="-1">
        <slot />
      </v-container>
    </v-main>
  </v-layout>
</template>

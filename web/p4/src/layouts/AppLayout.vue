<script setup>
import { ref } from 'vue'
import Sidebar from '../components/Sidebar.vue'
import Topbar from '../components/Topbar.vue'

defineProps({
  navigationItems: {
    type: Array,
    required: true,
  },
  activeId: {
    type: String,
    required: true,
  },
  showLogout: {
    type: Boolean,
    default: false,
  },
})

const emit = defineEmits(['navigate', 'logout'])

const sidebarCollapsed = ref(false)
const mobileMenuOpen = ref(false)

function navigate(id) {
  emit('navigate', id)
  mobileMenuOpen.value = false
}
</script>

<template>
  <v-layout class="app-shell" :class="{ 'is-sidebar-collapsed': sidebarCollapsed }">
    <Topbar
      :sidebar-collapsed="sidebarCollapsed"
      :show-logout="showLogout"
      @toggle-sidebar="sidebarCollapsed = !sidebarCollapsed"
      @open-mobile-menu="mobileMenuOpen = true"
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

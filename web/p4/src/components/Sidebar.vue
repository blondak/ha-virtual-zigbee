<script setup>
import { Cpu, PanelLeftClose, PanelLeftOpen, X } from '@lucide/vue'
import { computed } from 'vue'
import BaseButton from './ui/BaseButton.vue'
import NavigationMenu from './NavigationMenu.vue'

const props = defineProps({
  items: {
    type: Array,
    required: true,
  },
  activeId: {
    type: String,
    required: true,
  },
  collapsed: {
    type: Boolean,
    default: false,
  },
  mobileOpen: {
    type: Boolean,
    default: false,
  },
})

defineEmits(['navigate', 'toggleCollapsed', 'closeMobile'])

const collapseLabel = computed(() => (props.collapsed ? 'Expand sidebar' : 'Collapse sidebar'))
</script>

<template>
  <div v-if="mobileOpen" class="sidebar-overlay" aria-hidden="true" @click="$emit('closeMobile')"></div>

  <aside class="sidebar" :class="{ 'is-collapsed': collapsed, 'is-mobile-open': mobileOpen }">
    <div class="sidebar__brand">
      <span class="sidebar__brand-mark" aria-hidden="true">
        <Cpu :size="22" />
      </span>
      <div v-if="!collapsed" class="sidebar__brand-text">
        <strong>Zigbee Mirror</strong>
        <span>ESP32-P4</span>
      </div>
      <BaseButton class="sidebar__close mobile-only" variant="ghost" size="icon" aria-label="Close menu" @click="$emit('closeMobile')">
        <template #icon>
          <X :size="18" />
        </template>
      </BaseButton>
    </div>

    <NavigationMenu :items="items" :active-id="activeId" :collapsed="collapsed" @navigate="$emit('navigate', $event)" />

    <div class="sidebar__footer">
      <div v-if="!collapsed" class="sidebar__status">
        <span class="sidebar__status-dot" aria-hidden="true"></span>
        <span>Local bridge</span>
      </div>
      <BaseButton
        class="desktop-only"
        variant="ghost"
        size="icon"
        :aria-label="collapseLabel"
        :title="collapseLabel"
        @click="$emit('toggleCollapsed')"
      >
        <template #icon>
          <PanelLeftOpen v-if="collapsed" :size="18" />
          <PanelLeftClose v-else :size="18" />
        </template>
      </BaseButton>
    </div>
  </aside>
</template>

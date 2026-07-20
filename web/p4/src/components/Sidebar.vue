<script setup>
import { Cpu, PanelLeftClose, PanelLeftOpen, X } from '@lucide/vue'
import { computed } from 'vue'
import { useDisplay } from 'vuetify'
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

const emit = defineEmits(['navigate', 'toggleCollapsed', 'closeMobile'])

const { smAndDown } = useDisplay()
const collapseLabel = computed(() => (props.collapsed ? 'Expand sidebar' : 'Collapse sidebar'))
const drawerOpen = computed(() => (smAndDown.value ? props.mobileOpen : true))
const rail = computed(() => !smAndDown.value && props.collapsed)

function onDrawerUpdate(value) {
  if (!value && smAndDown.value) {
    emit('closeMobile')
  }
}
</script>

<template>
  <v-navigation-drawer
    class="sidebar"
    :class="{ 'is-collapsed': rail }"
    :model-value="drawerOpen"
    :rail="rail"
    :temporary="smAndDown"
    :width="268"
    :rail-width="82"
    tag="aside"
    @update:model-value="onDrawerUpdate"
  >
    <div class="sidebar__brand">
      <span class="sidebar__brand-mark" aria-hidden="true">
        <Cpu :size="22" />
      </span>
      <div v-if="!rail" class="sidebar__brand-text">
        <strong>Zigbee Mirror</strong>
        <span>ESP32-P4</span>
      </div>
      <BaseButton class="sidebar__close mobile-only" variant="ghost" size="icon" aria-label="Close menu" @click="$emit('closeMobile')">
        <template #icon>
          <X :size="18" />
        </template>
      </BaseButton>
    </div>

    <NavigationMenu :items="items" :active-id="activeId" :collapsed="rail" @navigate="$emit('navigate', $event)" />

    <div class="sidebar__footer">
      <div v-if="!rail" class="sidebar__status">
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
  </v-navigation-drawer>
</template>

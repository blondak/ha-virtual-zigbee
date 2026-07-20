<script setup>
import { PanelLeftClose, PanelLeftOpen, X } from '@lucide/vue'
import { computed } from 'vue'
import { useDisplay } from 'vuetify'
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
    name="sidebar"
    order="1"
    tag="aside"
    @update:model-value="onDrawerUpdate"
  >
    <div class="sidebar__header">
      <v-list-subheader v-if="!rail">Application</v-list-subheader>
      <v-btn class="sidebar__close mobile-only" variant="text" icon aria-label="Close menu" @click="$emit('closeMobile')">
        <X :size="18" />
      </v-btn>
    </div>

    <NavigationMenu :items="items" :active-id="activeId" :collapsed="rail" @navigate="$emit('navigate', $event)" />

    <div class="sidebar__footer">
      <div v-if="!rail" class="sidebar__status">
        <span class="sidebar__status-dot" aria-hidden="true"></span>
        <span>Local bridge</span>
      </div>
      <v-btn
        class="desktop-only"
        variant="text"
        icon
        :aria-label="collapseLabel"
        :title="collapseLabel"
        @click="$emit('toggleCollapsed')"
      >
        <PanelLeftOpen v-if="collapsed" :size="18" />
        <PanelLeftClose v-else :size="18" />
      </v-btn>
    </div>
  </v-navigation-drawer>
</template>

<script setup>
defineProps({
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
})

defineEmits(['navigate'])

function itemIsActive(item, activeId) {
  return item.id === activeId || item.children?.some((child) => itemIsActive(child, activeId))
}
</script>

<template>
  <nav class="navigation-menu" aria-label="Primary navigation">
    <v-list class="navigation-menu__list" density="comfortable" nav>
      <template v-for="item in items" :key="item.id">
        <v-list-item
          class="navigation-menu__item"
          :active="itemIsActive(item, activeId)"
          :class="{ 'is-active': itemIsActive(item, activeId) }"
          :title="collapsed ? item.label : undefined"
          :aria-current="itemIsActive(item, activeId) ? 'page' : undefined"
          @click="$emit('navigate', item.id)"
        >
          <template #prepend>
            <component :is="item.icon" class="navigation-menu__icon" :size="20" aria-hidden="true" />
          </template>
          <v-list-item-title v-if="!collapsed" class="navigation-menu__label">{{ item.label }}</v-list-item-title>
        </v-list-item>

        <v-list v-if="item.children?.length && !collapsed" class="navigation-menu__children" density="compact" nav>
          <v-list-item
            v-for="child in item.children"
            :key="child.id"
            class="navigation-menu__item navigation-menu__item--child"
            :active="itemIsActive(child, activeId)"
            :class="{ 'is-active': itemIsActive(child, activeId) }"
            :aria-current="itemIsActive(child, activeId) ? 'page' : undefined"
            @click="$emit('navigate', child.id)"
          >
            <template #prepend>
              <component :is="child.icon" class="navigation-menu__icon" :size="18" aria-hidden="true" />
            </template>
            <v-list-item-title class="navigation-menu__label">{{ child.label }}</v-list-item-title>
          </v-list-item>
        </v-list>
      </template>
    </v-list>
  </nav>
</template>

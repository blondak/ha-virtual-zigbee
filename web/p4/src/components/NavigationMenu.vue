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
    <v-list
      class="navigation-menu__list"
      nav
      :selected="[activeId]"
      selected-class="is-active"
    >
      <template v-for="item in items" :key="item.id">
        <v-list-item
          v-if="!item.children?.length"
          class="navigation-menu__item"
          :active="itemIsActive(item, activeId)"
          :class="{ 'is-active': itemIsActive(item, activeId) }"
          :value="item.id"
          :title="collapsed ? item.label : undefined"
          :aria-current="itemIsActive(item, activeId) ? 'page' : undefined"
          @click="$emit('navigate', item.id)"
        >
          <template #prepend>
            <component :is="item.icon" class="navigation-menu__icon" :size="20" aria-hidden="true" />
          </template>
          <v-list-item-title v-if="!collapsed" class="navigation-menu__label">{{ item.label }}</v-list-item-title>
        </v-list-item>

        <v-list-group v-else-if="!collapsed" :value="item.id">
          <template #activator="{ props: activatorProps }">
            <v-list-item
              v-bind="activatorProps"
              class="navigation-menu__item"
              :active="itemIsActive(item, activeId)"
              :class="{ 'is-active': itemIsActive(item, activeId) }"
              :value="item.id"
              :aria-current="item.id === activeId ? 'page' : undefined"
              @click.stop="$emit('navigate', item.id)"
            >
              <template #prepend>
                <component :is="item.icon" class="navigation-menu__icon" :size="20" aria-hidden="true" />
              </template>
              <v-list-item-title class="navigation-menu__label">{{ item.label }}</v-list-item-title>
            </v-list-item>
          </template>

          <v-list-item
            v-for="child in item.children"
            :key="child.id"
            class="navigation-menu__item navigation-menu__item--child"
            :active="itemIsActive(child, activeId)"
            :class="{ 'is-active': itemIsActive(child, activeId) }"
            :value="child.id"
            :aria-current="itemIsActive(child, activeId) ? 'page' : undefined"
            @click="$emit('navigate', child.id)"
          >
            <template #prepend>
              <component :is="child.icon" class="navigation-menu__icon" :size="18" aria-hidden="true" />
            </template>
            <v-list-item-title class="navigation-menu__label">{{ child.label }}</v-list-item-title>
          </v-list-item>
        </v-list-group>

        <v-list-item
          v-else
          class="navigation-menu__item"
          :active="itemIsActive(item, activeId)"
          :class="{ 'is-active': itemIsActive(item, activeId) }"
          :value="item.id"
          :title="item.label"
          :aria-current="itemIsActive(item, activeId) ? 'page' : undefined"
          @click="$emit('navigate', item.id)"
        >
          <template #prepend>
            <component :is="item.icon" class="navigation-menu__icon" :size="20" aria-hidden="true" />
          </template>
        </v-list-item>
      </template>
    </v-list>
  </nav>
</template>

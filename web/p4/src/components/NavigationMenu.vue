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
    <ul>
      <li v-for="item in items" :key="item.id">
        <button
          class="navigation-menu__item"
          :class="{ 'is-active': itemIsActive(item, activeId) }"
          type="button"
          :title="collapsed ? item.label : undefined"
          :aria-current="itemIsActive(item, activeId) ? 'page' : undefined"
          @click="$emit('navigate', item.id)"
        >
          <component :is="item.icon" class="navigation-menu__icon" :size="20" aria-hidden="true" />
          <span v-if="!collapsed" class="navigation-menu__label">{{ item.label }}</span>
        </button>

        <ul v-if="item.children?.length && !collapsed" class="navigation-menu__children">
          <li v-for="child in item.children" :key="child.id">
            <button
              class="navigation-menu__item navigation-menu__item--child"
              :class="{ 'is-active': itemIsActive(child, activeId) }"
              type="button"
              :aria-current="itemIsActive(child, activeId) ? 'page' : undefined"
              @click="$emit('navigate', child.id)"
            >
              <component :is="child.icon" class="navigation-menu__icon" :size="18" aria-hidden="true" />
              <span class="navigation-menu__label">{{ child.label }}</span>
            </button>
          </li>
        </ul>
      </li>
    </ul>
  </nav>
</template>

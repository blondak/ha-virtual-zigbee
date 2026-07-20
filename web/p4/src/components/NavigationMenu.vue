<script setup>
import { useI18n } from 'vue-i18n'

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
const { t } = useI18n({ useScope: 'global' })

function itemLabel(item) {
  return item.labelKey ? t(item.labelKey) : item.label
}
</script>

<template>
  <nav class="navigation-menu" :aria-label="t('navigation.primary')">
    <v-list
      class="navigation-menu__list"
      nav
      color="primary"
      :selected="[activeId]"
    >
      <template v-for="(group, groupIndex) in items" :key="group.id">
        <v-list-subheader v-if="!collapsed && !group.hideLabel">{{ itemLabel(group) }}</v-list-subheader>
        <v-divider v-else-if="groupIndex > 0" class="my-2" />

        <v-list-item
          v-for="item in group.children || [group]"
          :key="item.id"
          class="navigation-menu__item"
          :active="item.id === activeId"
          :value="item.id"
          :aria-current="item.id === activeId ? 'page' : undefined"
          @click="$emit('navigate', item.id)"
        >
          <template #prepend>
            <v-badge :model-value="item.attention" color="warning" dot>
              <component :is="item.icon" class="navigation-menu__icon" :size="20" aria-hidden="true" />
            </v-badge>
          </template>
          <v-list-item-title v-if="!collapsed" class="navigation-menu__label">{{ itemLabel(item) }}</v-list-item-title>
          <template v-if="item.attention && !collapsed" #append>
            <v-chip color="warning" size="x-small" variant="tonal">{{ t('navigation.required') }}</v-chip>
          </template>
          <v-tooltip v-if="collapsed" activator="parent" location="end">{{ itemLabel(item) }}</v-tooltip>
        </v-list-item>
      </template>
    </v-list>
  </nav>
</template>

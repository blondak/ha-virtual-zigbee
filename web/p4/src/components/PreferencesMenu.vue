<script setup>
import { LogOut, UserCircle } from '@lucide/vue'
import { useI18n } from 'vue-i18n'
import { usePreferences } from '../composables/usePreferences'

defineProps({
  showLabel: {
    type: Boolean,
    default: true,
  },
  showLogout: {
    type: Boolean,
    default: false,
  },
})

defineEmits(['logout'])

const { t } = useI18n({ useScope: 'global' })
const {
  locale,
  localeOptions,
  setLocale,
  themeMode,
  themeOptions,
  setTheme,
  uiMode,
  uiModeOptions,
  setUiMode,
  refreshIntervalMs,
  refreshIntervalOptions,
  setRefreshInterval,
} = usePreferences()
</script>

<template>
  <v-menu location="bottom end" :close-on-content-click="false">
    <template #activator="{ props: menuProps }">
      <v-btn
        v-bind="menuProps"
        variant="text"
        :icon="!showLabel"
        :aria-label="t('preferences.menu')"
        :title="t('preferences.menu')"
      >
        <UserCircle :size="19" :class="{ 'mr-2': showLabel }" />
        <span v-if="showLabel">{{ t('common.admin') }}</span>
      </v-btn>
    </template>

    <v-card width="320" max-width="calc(100vw - 24px)">
      <v-card-item :title="t('preferences.title')" :subtitle="t('preferences.subtitle')" />
      <v-card-text class="d-flex flex-column ga-3">
        <v-select
          :model-value="locale"
          :items="localeOptions"
          item-title="label"
          item-value="id"
          :label="t('preferences.language')"
          density="compact"
          hide-details
          @update:model-value="setLocale"
        />
        <v-select
          :model-value="themeMode"
          :items="themeOptions"
          item-title="label"
          item-value="id"
          :label="t('preferences.theme')"
          density="compact"
          hide-details
          @update:model-value="setTheme"
        />
        <v-select
          :model-value="uiMode"
          :items="uiModeOptions"
          item-title="label"
          item-value="id"
          :label="t('preferences.uiLevel')"
          density="compact"
          hide-details
          @update:model-value="setUiMode"
        />
        <v-select
          :model-value="refreshIntervalMs"
          :items="refreshIntervalOptions"
          item-title="label"
          item-value="value"
          :label="t('preferences.autoRefresh')"
          density="compact"
          hide-details
          @update:model-value="setRefreshInterval"
        />
      </v-card-text>

      <template v-if="showLogout">
        <v-divider />
        <v-card-actions>
          <v-btn variant="text" block @click="$emit('logout')">
            <template #prepend>
              <LogOut :size="18" />
            </template>
            {{ t('common.signOut') }}
          </v-btn>
        </v-card-actions>
      </template>
    </v-card>
  </v-menu>
</template>

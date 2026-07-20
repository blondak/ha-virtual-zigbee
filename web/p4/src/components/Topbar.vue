<script setup>
import { Check, ChevronDown, Cpu, Languages, LogOut, Menu, RefreshCcw, SlidersHorizontal, UserCircle } from '@lucide/vue'
import { computed } from 'vue'
import { useI18n } from 'vue-i18n'
import { useDisplay } from 'vuetify'
import { useLocale } from '../composables/useLocale'
import ThemeToggle from './ThemeToggle.vue'

const props = defineProps({
  title: {
    type: String,
    required: true,
  },
  subtitle: {
    type: String,
    default: '',
  },
  sidebarCollapsed: {
    type: Boolean,
    default: false,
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

const emit = defineEmits(['refresh', 'toggleSidebar', 'openMobileMenu', 'changeUiMode', 'logout'])

const { mdAndDown, smAndDown, xs } = useDisplay()
const { t } = useI18n({ useScope: 'global' })
const { locale, localeOptions, setLocale } = useLocale()
const menuLabel = computed(() => t(mdAndDown.value ? 'common.openMenu' : props.sidebarCollapsed ? 'common.expandSidebar' : 'common.collapseSidebar'))
const appBarHeight = computed(() => (xs.value ? 112 : 64))
const showLabels = computed(() => !smAndDown.value)

const uiModes = [
  { id: 'standard', labelKey: 'uiMode.standard' },
  { id: 'advanced', labelKey: 'uiMode.advanced' },
  { id: 'debug', labelKey: 'uiMode.debug' },
]
const currentUiMode = computed(() => uiModes.find((mode) => mode.id === props.uiMode) ?? uiModes[0])
const currentUiModeLabel = computed(() => t(currentUiMode.value.labelKey))
const uiModeLabel = computed(() => t('uiMode.label', { mode: currentUiModeLabel.value }))
const refreshLabel = computed(() => t(props.loading ? 'common.refreshing' : 'common.refresh'))

function changeUiMode(mode) {
  if (mode) {
    emit('changeUiMode', mode)
  }
}

function toggleMenu() {
  emit(mdAndDown.value ? 'openMobileMenu' : 'toggleSidebar')
}
</script>

<template>
  <v-app-bar class="topbar" color="primary" :height="appBarHeight" name="topbar" order="0" tag="header">
    <div class="topbar__leading">
      <v-btn variant="text" icon :aria-label="menuLabel" :title="menuLabel" @click="toggleMenu">
        <Menu :size="20" />
      </v-btn>

      <div class="topbar__brand">
        <v-avatar color="surface" size="40">
          <Cpu :size="22" />
        </v-avatar>
        <span v-if="showLabels">{{ t('app.name') }}</span>
      </div>

      <span class="topbar__context desktop-only">{{ title }}</span>
    </div>

    <template #append>
      <div class="topbar__actions">
        <v-menu location="bottom end">
          <template #activator="{ props: menuProps }">
            <v-btn v-bind="menuProps" variant="text" :icon="!showLabels" :aria-label="uiModeLabel" :title="uiModeLabel">
              <SlidersHorizontal :size="18" />
              <span v-if="showLabels">{{ t('uiMode.shortLabel', { mode: currentUiModeLabel }) }}</span>
              <ChevronDown v-if="showLabels" :size="16" />
            </v-btn>
          </template>
          <v-list density="compact" nav :aria-label="t('uiMode.menu')">
            <v-list-item
              v-for="mode in uiModes"
              :key="mode.id"
              :active="mode.id === uiMode"
              :title="t(mode.labelKey)"
              :value="mode.id"
              color="primary"
              @click="changeUiMode(mode.id)"
            />
          </v-list>
        </v-menu>
        <ThemeToggle />

        <v-menu v-if="showLogout" location="bottom end">
          <template #activator="{ props: menuProps }">
            <v-btn v-bind="menuProps" variant="text" :icon="!showLabels" :aria-label="t('common.adminMenu')" :title="t('common.adminMenu')">
              <UserCircle :size="19" />
              <span v-if="showLabels">{{ t('common.admin') }}</span>
              <ChevronDown v-if="showLabels" :size="16" />
            </v-btn>
          </template>
          <v-list min-width="220" :aria-label="t('common.adminMenu')">
            <v-list-subheader>{{ t('preferences.language') }}</v-list-subheader>
            <v-list-item
              v-for="option in localeOptions"
              :key="option.id"
              :active="locale === option.id"
              :title="option.label"
              :value="option.id"
              color="primary"
              @click="setLocale(option.id)"
            >
              <template #prepend>
                <Languages :size="18" />
              </template>
              <template v-if="locale === option.id" #append>
                <Check :size="17" :aria-label="t('common.selected')" />
              </template>
            </v-list-item>
            <v-divider />
            <v-list-item :title="t('common.signOut')" @click="$emit('logout')">
              <template #prepend>
                <LogOut :size="18" />
              </template>
            </v-list-item>
          </v-list>
        </v-menu>

        <v-btn
          variant="text"
          :icon="!showLabels"
          :loading="loading"
          :disabled="loading"
          :aria-label="refreshLabel"
          :title="refreshLabel"
          @click="$emit('refresh')"
        >
          <RefreshCcw :size="17" :class="{ 'is-spinning': loading }" />
          <span v-if="showLabels">{{ t('common.refresh') }}</span>
        </v-btn>
      </div>
    </template>
  </v-app-bar>
</template>

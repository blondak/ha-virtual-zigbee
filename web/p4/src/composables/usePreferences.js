import { computed, readonly, ref } from 'vue'
import { useI18n } from 'vue-i18n'
import { useLocale } from './useLocale'
import { useTheme } from './useTheme'

const uiModeStorageKey = 'zigbee-mirror-ui-mode'
const refreshIntervalStorageKey = 'zigbee-mirror-refresh-interval'

export const uiModeRank = {
  standard: 0,
  advanced: 1,
  debug: 2,
}

const allowedRefreshIntervals = [0, 5000, 10000, 30000, 60000]
const uiMode = ref(readStoredUiMode())
const refreshIntervalMs = ref(readStoredRefreshInterval())

function readStoredUiMode() {
  try {
    const stored = window.localStorage.getItem(uiModeStorageKey)
    return stored && Object.prototype.hasOwnProperty.call(uiModeRank, stored) ? stored : 'standard'
  } catch {
    return 'standard'
  }
}

function readStoredRefreshInterval() {
  try {
    const saved = window.localStorage.getItem(refreshIntervalStorageKey)
    if (saved === null) {
      return 10000
    }
    const stored = Number(saved)
    return allowedRefreshIntervals.includes(stored) ? stored : 10000
  } catch {
    return 10000
  }
}

function persist(key, value) {
  try {
    window.localStorage.setItem(key, String(value))
  } catch {
    // Preferences remain usable when storage is unavailable.
  }
}

export function usePreferences() {
  const { t } = useI18n({ useScope: 'global' })
  const localePreference = useLocale()
  const themePreference = useTheme()

  const uiModeOptions = computed(() => [
    { id: 'standard', label: t('uiMode.standard') },
    { id: 'advanced', label: t('uiMode.advanced') },
    { id: 'debug', label: t('uiMode.debug') },
  ])
  const themeOptions = computed(() => [
    { id: 'auto', label: t('theme.auto') },
    { id: 'light', label: t('theme.light') },
    { id: 'dark', label: t('theme.dark') },
  ])
  const refreshIntervalOptions = computed(() => [
    { value: 0, label: t('preferences.refreshOff') },
    ...allowedRefreshIntervals.slice(1).map((value) => ({
      value,
      label: t('preferences.refreshEverySeconds', { count: value / 1000 }),
    })),
  ])

  function setUiMode(value) {
    if (!Object.prototype.hasOwnProperty.call(uiModeRank, value)) {
      return
    }
    uiMode.value = value
    persist(uiModeStorageKey, value)
  }

  function setRefreshInterval(value) {
    const parsed = Number(value)
    if (!allowedRefreshIntervals.includes(parsed)) {
      return
    }
    refreshIntervalMs.value = parsed
    persist(refreshIntervalStorageKey, parsed)
  }

  return {
    ...localePreference,
    ...themePreference,
    themeOptions,
    uiMode: readonly(uiMode),
    uiModeOptions,
    refreshIntervalMs: readonly(refreshIntervalMs),
    refreshIntervalOptions,
    setUiMode,
    setRefreshInterval,
  }
}

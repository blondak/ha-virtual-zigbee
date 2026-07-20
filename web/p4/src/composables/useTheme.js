import { computed, readonly, ref, watch } from 'vue'

const storageKey = 'zigbee-mirror-theme'
const theme = ref('light')
const themeMode = ref('auto')
let initialized = false

function readStoredTheme() {
  try {
    const stored = window.localStorage.getItem(storageKey)
    return stored === 'dark' || stored === 'light' || stored === 'auto' ? stored : 'auto'
  } catch {
    return 'auto'
  }
}

function writeStoredTheme(value) {
  try {
    window.localStorage.setItem(storageKey, value)
  } catch {
    // Theme persistence is best-effort only.
  }
}

function systemTheme() {
  return window.matchMedia?.('(prefers-color-scheme: dark)').matches ? 'dark' : 'light'
}

function resolvedThemeForMode(value) {
  return value === 'auto' ? systemTheme() : value
}

function applyTheme(value) {
  document.documentElement.classList.toggle('v-theme--light', value === 'light')
  document.documentElement.classList.toggle('v-theme--dark', value === 'dark')
  document.documentElement.style.colorScheme = value
}

function initTheme() {
  if (initialized) {
    return
  }

  initialized = true
  themeMode.value = readStoredTheme()
  theme.value = resolvedThemeForMode(themeMode.value)

  watch(theme, applyTheme, { immediate: true })

  const mediaQuery = window.matchMedia?.('(prefers-color-scheme: dark)')
  mediaQuery?.addEventListener('change', () => {
    if (themeMode.value === 'auto') {
      theme.value = systemTheme()
    }
  })
}

export function useTheme() {
  initTheme()

  function setTheme(value) {
    themeMode.value = value === 'dark' || value === 'light' ? value : 'auto'
    theme.value = resolvedThemeForMode(themeMode.value)
    writeStoredTheme(themeMode.value)
  }

  function toggleTheme() {
    setTheme(theme.value === 'dark' ? 'light' : 'dark')
  }

  return {
    theme: readonly(theme),
    themeMode: readonly(themeMode),
    isDark: computed(() => theme.value === 'dark'),
    isAutoTheme: computed(() => themeMode.value === 'auto'),
    setTheme,
    toggleTheme,
  }
}

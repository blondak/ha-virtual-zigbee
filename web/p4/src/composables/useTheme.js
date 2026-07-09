import { computed, readonly, ref, watch } from 'vue'

const storageKey = 'zigbee-mirror-theme'
const theme = ref('light')
const userTheme = ref('')
let initialized = false

function readStoredTheme() {
  try {
    const stored = window.localStorage.getItem(storageKey)
    return stored === 'dark' || stored === 'light' ? stored : ''
  } catch {
    return ''
  }
}

function writeStoredTheme(value) {
  try {
    window.localStorage.setItem(storageKey, value)
  } catch {
    // Theme persistence is best-effort only.
  }
}

function removeStoredTheme() {
  try {
    window.localStorage.removeItem(storageKey)
  } catch {
    // Theme persistence is best-effort only.
  }
}

function systemTheme() {
  return window.matchMedia?.('(prefers-color-scheme: dark)').matches ? 'dark' : 'light'
}

function applyTheme(value) {
  document.documentElement.dataset.theme = value
  document.documentElement.style.colorScheme = value
}

function initTheme() {
  if (initialized) {
    return
  }

  initialized = true
  userTheme.value = readStoredTheme()
  theme.value = userTheme.value || systemTheme()

  watch(theme, applyTheme, { immediate: true })

  const mediaQuery = window.matchMedia?.('(prefers-color-scheme: dark)')
  mediaQuery?.addEventListener('change', () => {
    if (!userTheme.value) {
      theme.value = systemTheme()
    }
  })
}

export function useTheme() {
  initTheme()

  function setTheme(value) {
    userTheme.value = value
    theme.value = value
    writeStoredTheme(value)
  }

  function resetTheme() {
    userTheme.value = ''
    removeStoredTheme()
    theme.value = systemTheme()
  }

  function toggleTheme() {
    setTheme(theme.value === 'dark' ? 'light' : 'dark')
  }

  return {
    theme: readonly(theme),
    isDark: computed(() => theme.value === 'dark'),
    hasUserTheme: computed(() => Boolean(userTheme.value)),
    setTheme,
    resetTheme,
    toggleTheme,
  }
}

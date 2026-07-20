import { computed } from 'vue'
import { useI18n } from 'vue-i18n'
import { localeStorageKey, supportedLocales } from '../plugins/i18n'

export function useLocale() {
  const { locale, t } = useI18n({ useScope: 'global' })

  const localeOptions = computed(() => [
    { id: 'en', label: t('preferences.english') },
    { id: 'cs', label: t('preferences.czech') },
  ])

  function setLocale(value) {
    if (!supportedLocales.includes(value)) {
      return
    }

    locale.value = value
    document.documentElement.lang = value
    try {
      window.localStorage.setItem(localeStorageKey, value)
    } catch {
      // Locale persistence is best-effort only.
    }
  }

  return {
    locale,
    localeOptions,
    setLocale,
  }
}

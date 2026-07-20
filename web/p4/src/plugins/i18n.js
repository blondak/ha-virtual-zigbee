import { createI18n } from 'vue-i18n'
import cs from '../locales/cs'
import en from '../locales/en'

export const localeStorageKey = 'zigbee-mirror-locale'
export const supportedLocales = ['en', 'cs']

function localeCode(value) {
  const language = String(value || '').toLowerCase().split('-')[0]
  return supportedLocales.includes(language) ? language : ''
}

function storedLocale() {
  try {
    const value = window.localStorage.getItem(localeStorageKey)
    return supportedLocales.includes(value) ? value : ''
  } catch {
    return ''
  }
}

function browserLocale() {
  const languages = Array.isArray(window.navigator?.languages) && window.navigator.languages.length > 0
    ? window.navigator.languages
    : [window.navigator?.language]
  for (const language of languages) {
    const supported = localeCode(language)
    if (supported) {
      return supported
    }
  }
  return 'en'
}

export const initialLocale = storedLocale() || browserLocale()

export default createI18n({
  legacy: false,
  locale: initialLocale,
  fallbackLocale: 'en',
  messages: { en, cs },
})

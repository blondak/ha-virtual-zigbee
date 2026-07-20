import 'vuetify/styles'
import { createVuetify } from 'vuetify'

export default createVuetify({
  defaults: {
    VAlert: {
      border: 'start',
      density: 'comfortable',
      icon: false,
      rounded: 'lg',
      variant: 'tonal',
    },
    VBtn: {
      flat: true,
      rounded: 'lg',
      slim: true,
      variant: 'tonal',
    },
    VCard: {
      rounded: 'lg',
      variant: 'flat',
    },
    VChip: {
      density: 'comfortable',
      rounded: 'pill',
      variant: 'tonal',
    },
    VCheckbox: {
      density: 'comfortable',
    },
    VFileInput: {
      density: 'comfortable',
      prependIcon: '',
      variant: 'outlined',
    },
    VList: {
      bgColor: 'transparent',
      density: 'comfortable',
      nav: true,
    },
    VListItem: {
      rounded: 'lg',
    },
    VSelect: {
      density: 'comfortable',
      variant: 'outlined',
    },
    VTextField: {
      density: 'comfortable',
      variant: 'outlined',
    },
    VTextarea: {
      density: 'comfortable',
      variant: 'outlined',
    },
  },
  display: {
    mobileBreakpoint: 'md',
  },
  theme: {
    defaultTheme: 'light',
    themes: {
      light: {
        dark: false,
        colors: {
          background: '#f5f7f2',
          surface: '#ffffff',
          primary: '#2563eb',
          secondary: '#657064',
          success: '#1f7a4d',
          warning: '#a16207',
          error: '#b42318',
          info: '#2563eb',
        },
      },
      dark: {
        dark: true,
        colors: {
          background: '#111512',
          surface: '#181d19',
          primary: '#6aa6ff',
          secondary: '#a8b3aa',
          success: '#65d391',
          warning: '#f4c152',
          error: '#ff8a80',
          info: '#6aa6ff',
        },
      },
    },
  },
})

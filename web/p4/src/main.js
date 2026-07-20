import { createApp } from 'vue'
import App from './App.vue'
import i18n, { initialLocale } from './plugins/i18n'
import vuetify from './plugins/vuetify'
import './styles.css'

document.documentElement.lang = initialLocale

createApp(App).use(i18n).use(vuetify).mount('#app')

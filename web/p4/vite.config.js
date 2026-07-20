import { defineConfig } from 'vite'
import vue from '@vitejs/plugin-vue'
import vuetify, { transformAssetUrls } from 'vite-plugin-vuetify'

const p4ProxyTarget = process.env.P4_PROXY_TARGET || 'http://192.168.255.176'

export default defineConfig({
  plugins: [
    vue({
      template: { transformAssetUrls },
    }),
    vuetify({ autoImport: true }),
  ],
  build: {
    outDir: 'dist',
    emptyOutDir: true,
  },
  server: {
    proxy: {
      '/api': {
        target: p4ProxyTarget,
        changeOrigin: true,
        secure: false,
      },
    },
  },
})

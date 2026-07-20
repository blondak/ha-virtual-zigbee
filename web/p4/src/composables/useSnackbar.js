import { readonly, ref } from 'vue'

const visible = ref(false)
const message = ref('')
const color = ref('success')
const timeout = ref(5000)
const instance = ref(0)

export function useSnackbar() {
  function showSnackbar(nextMessage, options = {}) {
    if (!nextMessage) {
      return
    }

    message.value = String(nextMessage)
    color.value = options.color || 'success'
    timeout.value = Number(options.timeout) || 5000
    instance.value += 1
    visible.value = true
  }

  function closeSnackbar() {
    visible.value = false
  }

  return {
    visible: readonly(visible),
    message: readonly(message),
    color: readonly(color),
    timeout: readonly(timeout),
    instance: readonly(instance),
    showSnackbar,
    closeSnackbar,
  }
}

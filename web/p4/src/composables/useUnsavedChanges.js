import { computed, onBeforeUnmount, onMounted, shallowReactive } from 'vue'

const registrations = shallowReactive(new Map())

export function useUnsavedChanges({ id, label, isDirty, onDiscard }) {
  const registration = { id, label, isDirty, onDiscard }

  onMounted(() => {
    registrations.set(id, registration)
  })

  onBeforeUnmount(() => {
    if (registrations.get(id) === registration) {
      registrations.delete(id)
    }
  })

  return {
    discardChanges: () => onDiscard?.(),
  }
}

export function useUnsavedChangesGuard() {
  const dirtyRegistrations = computed(() => (
    [...registrations.values()].filter((registration) => registration.isDirty.value)
  ))
  const hasUnsavedChanges = computed(() => dirtyRegistrations.value.length > 0)
  const dirtyLabels = computed(() => dirtyRegistrations.value.map((registration) => registration.label))

  function discardAllChanges() {
    for (const registration of dirtyRegistrations.value) {
      registration.onDiscard?.()
    }
  }

  return {
    hasUnsavedChanges,
    dirtyLabels,
    discardAllChanges,
  }
}

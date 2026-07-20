import { computed } from 'vue'
import { Home, LoaderCircle, RadioTower, Server } from '@lucide/vue'

export function useBridgeStatus(props) {
  const mappings = computed(() => props.config?.config?.mappings ?? [])
  const setupRequired = computed(() => props.config?.setupRequired === true)
  const haConfigured = computed(() => Boolean(props.config?.config?.ha?.tokenConfigured))
  const haConnected = computed(() => props.health?.ha === 'connected')
  const h2Reachable = computed(() => Boolean(props.h2Status?.reachable))
  const h2Zigbee = computed(() => props.h2Status?.zigbee ?? {})
  const h2RestartPending = computed(() => Boolean(props.h2Link?.requiresRestart))
  const zigbeeConnected = computed(() => Boolean(h2Zigbee.value.joined))
  const p4Version = computed(() => props.health?.version ?? props.ota?.app?.version ?? '-')
  const h2Version = computed(() => props.h2Status?.firmware?.version ?? '-')

  const zigbeeStatusLabel = computed(() => {
    if (!h2Reachable.value) {
      return props.health?.zigbeeLink ?? 'unknown'
    }
    if (h2Zigbee.value.joined) {
      return 'connected'
    }
    if (h2Zigbee.value.pairingActive || h2Zigbee.value.pairingRequested) {
      return 'pairing'
    }
    if (h2Zigbee.value.restartRequired) {
      return 'restart required'
    }
    if (h2Zigbee.value.waitingForConfig) {
      return 'waiting for mapping'
    }
    if (h2Zigbee.value.started) {
      return 'ready to pair'
    }
    return 'not started'
  })

  const statusItems = computed(() => [
    {
      id: 'p4',
      label: 'P4 host',
      value: props.health?.ok ? 'Online' : 'Unknown',
      detail: p4Version.value,
      tone: props.health?.ok ? 'success' : 'neutral',
      status: props.health?.ok ? 'Online' : 'Unknown',
      icon: Server,
      progress: props.health?.ok ? 100 : 38,
    },
    {
      id: 'ha',
      label: 'Home Assistant',
      value: haConnected.value ? 'Connected' : haConfigured.value ? 'Configured' : 'Not configured',
      detail: props.health?.ha ?? 'unknown',
      tone: haConnected.value ? 'success' : 'warning',
      status: haConnected.value ? 'Active' : haConfigured.value ? 'Configured' : 'Missing',
      icon: Home,
      progress: haConnected.value ? 100 : haConfigured.value ? 68 : 34,
    },
    {
      id: 'h2',
      label: 'H2 radio',
      value: h2Reachable.value ? 'Online' : h2RestartPending.value ? 'Restart pending' : 'Offline',
      detail: h2Reachable.value ? h2Version.value : props.h2Status?.message ?? props.h2Link?.transport ?? 'unknown',
      tone: h2Reachable.value ? 'success' : 'warning',
      status: h2Reachable.value ? 'Active' : h2RestartPending.value ? 'Restart' : 'Offline',
      icon: RadioTower,
      progress: h2Reachable.value ? 100 : h2RestartPending.value ? 62 : 34,
    },
    {
      id: 'zigbee',
      label: 'Zigbee',
      value: zigbeeStatusLabel.value,
      detail: `${mappings.value.length} mappings`,
      tone: zigbeeConnected.value ? 'success' : 'warning',
      status: zigbeeConnected.value ? 'Active' : 'Attention',
      icon: LoaderCircle,
      progress: zigbeeConnected.value
        ? 100
        : h2Zigbee.value.pairingActive || h2Zigbee.value.pairingRequested
          ? 70
          : 40,
    },
  ])

  return {
    mappings,
    setupRequired,
    haConfigured,
    haConnected,
    h2Reachable,
    h2Zigbee,
    h2RestartPending,
    zigbeeConnected,
    zigbeeStatusLabel,
    p4Version,
    h2Version,
    statusItems,
  }
}

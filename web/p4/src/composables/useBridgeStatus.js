import { computed } from 'vue'
import { useI18n } from 'vue-i18n'
import { Home, LoaderCircle, RadioTower, Server } from '@lucide/vue'

export function useBridgeStatus(props) {
  const { t } = useI18n({ useScope: 'global' })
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
      return t('bridgeStatus.values.unknown')
    }
    if (h2Zigbee.value.joined) {
      return t('bridgeStatus.values.connected')
    }
    if (h2Zigbee.value.pairingActive || h2Zigbee.value.pairingRequested) {
      return t('bridgeStatus.values.pairing')
    }
    if (h2Zigbee.value.restartRequired) {
      return t('bridgeStatus.values.restartRequired')
    }
    if (h2Zigbee.value.waitingForConfig) {
      return t('bridgeStatus.values.waitingForMapping')
    }
    if (h2Zigbee.value.started) {
      return t('bridgeStatus.values.readyToPair')
    }
    return t('bridgeStatus.values.notStarted')
  })

  const statusItems = computed(() => [
    {
      id: 'p4',
      label: t('bridgeStatus.labels.p4'),
      value: props.health?.ok ? t('bridgeStatus.values.online') : t('bridgeStatus.values.unknown'),
      detail: p4Version.value,
      tone: props.health?.ok ? 'success' : 'neutral',
      icon: Server,
    },
    {
      id: 'ha',
      label: t('bridgeStatus.labels.ha'),
      value: haConnected.value
        ? t('bridgeStatus.values.connected')
        : haConfigured.value
          ? t('bridgeStatus.values.configured')
          : t('bridgeStatus.values.notConfigured'),
      detail: haConfigured.value ? t('bridgeStatus.details.haConfigured') : t('bridgeStatus.details.haMissing'),
      tone: haConnected.value ? 'success' : 'warning',
      icon: Home,
    },
    {
      id: 'h2',
      label: t('bridgeStatus.labels.h2'),
      value: h2Reachable.value
        ? t('bridgeStatus.values.online')
        : h2RestartPending.value
          ? t('bridgeStatus.values.restartPending')
          : t('bridgeStatus.values.offline'),
      detail: h2Reachable.value
        ? h2Version.value
        : props.h2Status?.message ?? props.h2Link?.transport ?? t('bridgeStatus.values.unknown'),
      tone: h2Reachable.value ? 'success' : 'warning',
      icon: RadioTower,
    },
    {
      id: 'zigbee',
      label: t('bridgeStatus.labels.zigbee'),
      value: zigbeeStatusLabel.value,
      detail: t('bridgeStatus.mappings', { count: mappings.value.length }),
      tone: zigbeeConnected.value ? 'success' : 'warning',
      icon: LoaderCircle,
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

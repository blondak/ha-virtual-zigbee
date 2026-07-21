import { Bug, Cable, LayoutDashboard, ListChecks, Network, Power, RadioTower, Upload, Waypoints } from '@lucide/vue'

const pages = {
  dashboard: {
    id: 'overview',
    label: 'Dashboard',
    labelKey: 'navigation.dashboard',
    route: '#overview',
    icon: LayoutDashboard,
  },
  setup: {
    id: 'setup',
    label: 'Setup',
    labelKey: 'navigation.setup',
    route: '#setup',
    icon: ListChecks,
  },
  mappings: {
    id: 'mappings',
    label: 'Mappings',
    labelKey: 'navigation.mappings',
    route: '#mappings',
    icon: Waypoints,
  },
  devices: {
    id: 'devices',
    label: 'Devices',
    labelKey: 'navigation.devices',
    route: '#devices',
    icon: Power,
  },
  network: {
    id: 'network',
    label: 'Network',
    labelKey: 'navigation.network',
    route: '#network',
    icon: Network,
  },
  mqtt: {
    id: 'mqtt',
    label: 'MQTT',
    labelKey: 'navigation.mqtt',
    route: '#mqtt',
    icon: RadioTower,
  },
  connections: {
    id: 'connections',
    label: 'H2 + Zigbee',
    labelKey: 'navigation.connections',
    route: '#connections',
    icon: Cable,
  },
  firmware: {
    id: 'firmware',
    label: 'Firmware',
    labelKey: 'navigation.firmware',
    route: '#firmware',
    icon: Upload,
  },
  diagnostics: {
    id: 'diagnostics',
    label: 'Diagnostics',
    labelKey: 'navigation.diagnostics',
    route: '#diagnostics',
    icon: Bug,
  },
}

function page(name, overrides = {}) {
  return { ...pages[name], ...overrides }
}

export function createNavigationItems({ setupRequired = false } = {}) {
  const items = []

  if (setupRequired) {
    items.push({
      id: 'getting-started',
      label: 'Getting started',
      labelKey: 'navigation.groups.gettingStarted',
      children: [page('setup', { attention: true })],
    })
  }

  items.push(
    {
      id: 'operations',
      label: 'Operations',
      labelKey: 'navigation.groups.operations',
      children: [page('dashboard'), page('devices')],
    },
    {
      id: 'configuration',
      label: 'Configuration',
      labelKey: 'navigation.groups.configuration',
      children: [page('mappings'), page('connections'), page('network'), page('mqtt')],
    },
    {
      id: 'maintenance',
      label: 'Maintenance',
      labelKey: 'navigation.groups.maintenance',
      children: [
        page('firmware'),
        ...(!setupRequired ? [page('setup', { label: 'Run setup again', labelKey: 'navigation.runSetupAgain' })] : []),
      ],
    },
    {
      id: 'diagnostics-group',
      label: 'Diagnostics',
      minMode: 'debug',
      hideLabel: true,
      children: [page('diagnostics')],
    },
  )

  return items
}

export const navigationItems = createNavigationItems()

export function flattenNavigationItems(items = navigationItems) {
  return items.flatMap((item) => [item, ...(item.children ? flattenNavigationItems(item.children) : [])])
}

export function findNavigationItem(id, items = navigationItems) {
  const flattened = flattenNavigationItems(items)
  return flattened.find((item) => item.route && item.id === id)
    ?? flattened.find((item) => item.route)
}

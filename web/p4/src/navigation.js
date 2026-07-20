import { Bug, Cable, LayoutDashboard, ListChecks, Network, Power, Upload, Waypoints } from '@lucide/vue'

export const navigationItems = [
  {
    id: 'overview',
    label: 'Dashboard',
    labelKey: 'navigation.dashboard',
    route: '#overview',
    icon: LayoutDashboard,
  },
  {
    id: 'setup',
    label: 'Setup',
    labelKey: 'navigation.setup',
    route: '#setup',
    icon: ListChecks,
  },
  {
    id: 'mappings',
    label: 'Mappings',
    labelKey: 'navigation.mappings',
    route: '#mappings',
    icon: Waypoints,
  },
  {
    id: 'devices',
    label: 'Devices',
    labelKey: 'navigation.devices',
    route: '#devices',
    icon: Power,
  },
  {
    id: 'network',
    label: 'Network',
    labelKey: 'navigation.network',
    route: '#network',
    icon: Network,
  },
  {
    id: 'connections',
    label: 'H2 + Zigbee',
    labelKey: 'navigation.connections',
    route: '#connections',
    icon: Cable,
  },
  {
    id: 'firmware',
    label: 'Firmware',
    labelKey: 'navigation.firmware',
    route: '#firmware',
    icon: Upload,
  },
  {
    id: 'diagnostics',
    label: 'Diagnostics',
    labelKey: 'navigation.diagnostics',
    route: '#diagnostics',
    icon: Bug,
    minMode: 'debug',
  },
]

export function flattenNavigationItems(items = navigationItems) {
  return items.flatMap((item) => [item, ...(item.children ? flattenNavigationItems(item.children) : [])])
}

export function findNavigationItem(id, items = navigationItems) {
  return flattenNavigationItems(items).find((item) => item.id === id) ?? items[0]
}

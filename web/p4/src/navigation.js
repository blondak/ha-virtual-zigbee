import { Bug, Cable, LayoutDashboard, ListChecks, Network, Power, Upload, Waypoints } from '@lucide/vue'

export const navigationItems = [
  {
    id: 'overview',
    label: 'Dashboard',
    route: '#overview',
    icon: LayoutDashboard,
  },
  {
    id: 'setup',
    label: 'Setup',
    route: '#setup',
    icon: ListChecks,
  },
  {
    id: 'mappings',
    label: 'Mappings',
    route: '#mappings',
    icon: Waypoints,
  },
  {
    id: 'devices',
    label: 'Devices',
    route: '#devices',
    icon: Power,
  },
  {
    id: 'network',
    label: 'Network',
    route: '#network',
    icon: Network,
  },
  {
    id: 'connections',
    label: 'H2 + Zigbee',
    route: '#connections',
    icon: Cable,
  },
  {
    id: 'firmware',
    label: 'Firmware',
    route: '#firmware',
    icon: Upload,
  },
  {
    id: 'diagnostics',
    label: 'Diagnostics',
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

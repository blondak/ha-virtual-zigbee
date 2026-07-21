import { expect, test } from '@playwright/test'

const apiPayloads = {
  '/api/auth/status': {
    configured: true,
    authenticated: true,
    csrfToken: 'playwright-token',
    passwordMinLength: 8,
  },
  '/api/health': {
    ok: true,
    version: '0.1.0+playwright',
    ha: 'connected',
    zigbeeLink: 'usb',
    h2LinkTransport: 'usb',
    build: {
      compact: 'playwright',
      timestamp: '2026-07-20T13:13:24+02:00',
    },
  },
  '/api/config': {
    setupRequired: false,
    config: {
      setupCompleted: true,
      ha: {
        url: 'https://homeassistant.local:8123',
        tokenConfigured: true,
      },
      mappings: [
        {
          endpointId: 1,
          domain: 'light',
          sensorKind: 'generic',
          entityId: 'light.demo',
          name: 'Demo light',
        },
      ],
    },
  },
  '/api/ota/status': {
    ok: true,
    state: 'idle',
    app: {
      version: '0.1.0+playwright',
    },
  },
  '/api/update': {
    ok: true,
    channel: 'stable',
    automaticChecks: true,
    installSupported: true,
    installBlocker: null,
    busy: false,
    operation: 'idle',
    phase: 'idle',
    progress: 100,
    current: {
      p4: '0.1.0+playwright',
      h2: '0.1.0+playwright',
    },
    available: {
      bundleVersion: '0.2.0',
      commit: '1234567890abcdef',
      publishedAt: '2026-07-21T08:00:00Z',
      releaseNotes: 'Signed stable test release.',
      p4: { version: '0.2.0', size: 900000, updateAvailable: true },
      h2: { version: '0.2.0', size: 700000, updateAvailable: true },
    },
    message: 'A signed firmware update is available',
    error: null,
  },
  '/api/h2/link-config': {
    transport: 'usb_serial_jtag',
    activeTransport: 'usb_serial_jtag',
    requiresRestart: false,
    firmwareFlashSupported: true,
  },
  '/api/h2/status': {
    reachable: true,
    firmware: {
      version: '0.1.0+playwright',
    },
    zigbee: {
      started: true,
      joined: true,
      pairingActive: false,
      pairingRequested: false,
      restartRequired: false,
      waitingForConfig: false,
      scan: {
        active: false,
        networks: [],
      },
    },
  },
  '/api/ha/connect-test': {
    connected: true,
    status: 200,
    message: 'Home Assistant connection verified.',
    request: {
      url: 'https://homeassistant.local:8123/api/',
      connectHost: 'homeassistant.local',
      connectPort: 8123,
    },
  },
  '/api/ha/entities': {
    ok: true,
    domain: 'all',
    count: 4,
    entities: [
      {
        entityId: 'light.demo',
        name: 'Demo light',
        state: 'on',
        domain: 'light',
        sensorKind: 'generic',
      },
      {
        entityId: 'switch.kitchen_plug',
        name: 'Kitchen plug',
        state: 'off',
        domain: 'switch',
        sensorKind: 'generic',
      },
      {
        entityId: 'sensor.living_room_temperature',
        name: 'Living room temperature',
        state: '21.4',
        domain: 'sensor',
        deviceClass: 'temperature',
        sensorKind: 'temperature',
      },
      {
        entityId: 'binary_sensor.front_door',
        name: 'Front door',
        state: 'off',
        domain: 'binary_sensor',
        deviceClass: 'door',
        sensorKind: 'generic',
      },
    ],
  },
  '/api/network': {
    status: {
      linkUp: true,
      ipv4: '192.168.1.20',
    },
    config: {
      mode: 'dhcp',
      restartRequired: false,
    },
  },
  '/api/mqtt': {
    ok: true,
    config: {
      enabled: false,
      host: 'mqtt.local',
      port: 1883,
      tls: false,
      username: 'zigbee-mirror',
      passwordConfigured: true,
      caCertConfigured: false,
      skipHostnameCheck: false,
      discoveryPrefix: 'homeassistant',
      baseTopic: '',
      heartbeatSeconds: 60,
    },
    status: {
      state: 'disabled',
      connected: false,
      lastError: null,
      reconnectCount: 0,
      publishCount: 0,
      deviceId: 'zigbee_mirror_aabbccddeeff',
      effectiveBaseTopic: 'zigbee-mirror/aabbccddeeff',
      availabilityTopic: 'zigbee-mirror/aabbccddeeff/availability',
      stateTopic: 'zigbee-mirror/aabbccddeeff/state',
      eventsTopic: 'zigbee-mirror/aabbccddeeff/events',
      discoveryTopic: 'homeassistant/device/zigbee_mirror_aabbccddeeff/config',
    },
  },
  '/api/p4/usb/devices': {
    ok: true,
    devices: [],
  },
  '/api/devices': {
    ok: true,
    haConfigured: true,
    count: 1,
    controllableCount: 1,
    devices: [
      {
        endpointId: 1,
        domain: 'light',
        name: 'Demo light',
        entityId: 'light.demo',
        state: 'on',
        on: true,
        available: true,
        controllable: true,
        zigbee: {
          supported: true,
          reported: true,
          state: 'on',
          on: true,
          sequence: 50012,
          reportedAtUptimeMs: 123456,
          ageMs: 1200,
          stale: false,
          synchronized: true,
          source: 'state_applied',
        },
        ha: {
          ok: true,
        },
      },
    ],
  },
}

test.beforeEach(async ({ page }) => {
  await page.route('**/api/**', async (route) => {
    const url = new URL(route.request().url())
    const payload = apiPayloads[url.pathname] ?? { ok: true }

    await route.fulfill({
      status: 200,
      contentType: 'application/json',
      body: JSON.stringify(payload),
    })
  })
})

test('app shell keeps drawer below the top app bar', async ({ page }, testInfo) => {
  await page.goto('/#overview')

  await expect(page.getByRole('heading', { name: 'Dashboard' })).toBeVisible()
  await expect(page.locator('.topbar')).toBeVisible()

  if (testInfo.project.name.includes('mobile')) {
    await page.getByRole('button', { name: 'Open menu' }).click()
  }

  const topbar = page.locator('.topbar')
  const drawer = page.locator('.sidebar')
  await expect(drawer).toBeVisible()

  const topbarBox = await topbar.boundingBox()
  const drawerBox = await drawer.boundingBox()

  if (!topbarBox || !drawerBox) {
    throw new Error('App shell layout boxes were not available')
  }

  expect(drawerBox.y).toBeGreaterThanOrEqual(topbarBox.y + topbarBox.height - 1)
  expect(topbarBox.height).toBe(64)
  await expect(page.locator('.navigation-menu [aria-current="page"]')).toContainText('Dashboard')
})

test('navigation is grouped and keeps the existing hash routes', async ({ page }, testInfo) => {
  await page.goto('/#overview')
  await expect(page.getByRole('heading', { name: 'Dashboard' })).toBeVisible()

  if (testInfo.project.name.includes('mobile')) {
    await page.getByRole('button', { name: 'Open menu' }).click()
  }

  const navigation = page.locator('.navigation-menu')
  await expect(navigation.getByText('Run setup again', { exact: true })).toBeVisible()
  await expect(navigation.locator('.v-badge__badge:visible')).toHaveCount(0)
  await expect.poll(() => navigation.locator('.v-list-subheader').allTextContents()).toEqual([
    'Operations',
    'Configuration',
    'Maintenance',
  ])
  await expect(navigation.getByRole('option', { name: 'Diagnostics' })).toHaveCount(0)
  await expect(navigation.getByRole('option', { name: 'MQTT' })).toBeVisible()

  await navigation.getByRole('option', { name: 'Devices' }).click()
  await expect(page).toHaveURL(/#devices$/)
  await expect(page.getByRole('heading', { name: 'Devices' })).toBeVisible()

  if (testInfo.project.name.includes('mobile')) {
    await page.getByRole('button', { name: 'Open menu' }).click()
  }
  await navigation.getByRole('option', { name: 'Run setup again' }).click()
  await expect(page).toHaveURL(/#setup$/)
  await expect(page.getByRole('heading', { name: 'Setup' })).toBeVisible()
})

test('required setup is promoted above normal navigation', async ({ page }, testInfo) => {
  await page.route('**/api/config', async (route) => {
    await route.fulfill({
      status: 200,
      contentType: 'application/json',
      body: JSON.stringify({
        ...apiPayloads['/api/config'],
        setupRequired: true,
      }),
    })
  })

  await page.goto('/#overview')
  await expect(page.getByRole('heading', { name: 'Dashboard' })).toBeVisible()

  if (testInfo.project.name.includes('mobile')) {
    await page.getByRole('button', { name: 'Open menu' }).click()
  }

  const navigation = page.locator('.navigation-menu')
  await expect(navigation.locator('.v-list-subheader').first()).toHaveText('Getting started')
  await expect(navigation.getByRole('option', { name: /Setup Required/ })).toBeVisible()
  await expect(navigation.locator('.v-badge__badge:visible')).toHaveCount(1)
  await expect(navigation.getByText('Run setup again', { exact: true })).toHaveCount(0)
})

test('unsaved mappings guard navigation and browser reload', async ({ page }, testInfo) => {
  await page.goto('/#mappings')
  await page.getByRole('button', { name: /Demo light/ }).click()
  const nameField = page.getByLabel('Name')
  await expect(nameField).toHaveValue('Demo light')
  await nameField.fill('Changed light')

  const beforeUnloadPrevented = await page.evaluate(() => {
    const event = new Event('beforeunload', { cancelable: true })
    return !window.dispatchEvent(event) && event.defaultPrevented
  })
  expect(beforeUnloadPrevented).toBe(true)

  if (testInfo.project.name.includes('mobile')) {
    await page.getByRole('button', { name: 'Open menu' }).click()
  }
  await page.locator('.navigation-menu').getByRole('option', { name: 'Devices' }).click()

  const dialog = page.getByRole('dialog', { name: 'Unsaved changes' })
  await expect(dialog).toContainText('Unsaved changes')
  await expect(dialog).toContainText('Mappings')
  await dialog.getByRole('button', { name: 'Stay on page' }).click()
  await expect(page).toHaveURL(/#mappings$/)
  await expect(nameField).toHaveValue('Changed light')

  if (testInfo.project.name.includes('mobile')) {
    await page.getByRole('button', { name: 'Open menu' }).click()
  }
  await page.locator('.navigation-menu').getByRole('option', { name: 'Devices' }).click()
  await page.getByRole('dialog', { name: 'Unsaved changes' }).getByRole('button', { name: 'Discard and continue' }).click()

  await expect(page).toHaveURL(/#devices$/)
  await expect(page.getByRole('heading', { name: 'Devices' })).toBeVisible()
})

test('mappings load Home Assistant entities and prefill a new endpoint', async ({ page }) => {
  const entitiesRequest = page.waitForRequest((request) => {
    const url = new URL(request.url())
    return url.pathname === '/api/ha/entities' && url.searchParams.get('domain') === 'all'
  })

  await page.goto('/#mappings')
  await entitiesRequest

  await expect(page.getByText('4 Home Assistant entities available')).toBeVisible()
  await page.getByRole('button', { name: 'Add mapping' }).first().click()

  const entityField = page.getByRole('combobox', { name: 'Home Assistant entity' })
  await entityField.click()
  await entityField.fill('Kitchen plug')
  await page.getByRole('option', { name: /Kitchen plug/ }).click()

  await expect(entityField).toHaveValue('Kitchen plug (switch.kitchen_plug)')
  await expect(page.getByLabel('Name')).toHaveValue('Kitchen plug')
  await expect(page.getByLabel('Zigbee presentation')).toHaveValue('Zigbee outlet')
  await expect(page.getByLabel('Endpoint ID')).toHaveCount(0)

  await page.getByRole('button', { name: 'User preferences' }).click()
  await page.getByLabel('UI level').locator('..').click()
  await page.getByRole('option', { name: 'Advanced' }).click()
  await expect(page.getByLabel('Endpoint ID')).toHaveValue('2')
})

test('mapping removal remains reversible until mappings are saved', async ({ page }) => {
  await page.goto('/#mappings')
  await expect(page.getByText('4 Home Assistant entities available')).toBeVisible()
  await page.getByRole('button', { name: /Demo light/ }).click()
  await page.getByRole('button', { name: 'Remove mapping' }).click()

  await expect(page.getByText('Mapping removed from the draft.')).toBeVisible()
  await expect(page.getByRole('button', { name: /Demo light/ })).toHaveCount(0)
  await page.getByRole('button', { name: 'Undo' }).click()

  await expect(page.getByRole('button', { name: /Demo light/ })).toBeVisible()
  await expect(page.getByLabel('Name')).toHaveValue('Demo light')
})

test('existing mappings remain manageable when Home Assistant entity loading fails', async ({ page }) => {
  await page.route('**/api/ha/entities?domain=all', async (route) => {
    await route.fulfill({
      status: 503,
      contentType: 'application/json',
      body: JSON.stringify({ error: 'Home Assistant unavailable' }),
    })
  })

  await page.goto('/#mappings')

  await expect(page.getByRole('alert')).toContainText('Home Assistant unavailable')
  await expect(page.getByRole('button', { name: 'Add mapping' })).toBeDisabled()
  await page.getByRole('button', { name: /Demo light/ }).click()
  await expect(page.getByText('Stored entity is not available')).toBeVisible()
  await expect(page.getByRole('button', { name: 'Remove mapping' })).toBeEnabled()
})

test('editable forms provide a local discard action', async ({ page }, testInfo) => {
  await page.addInitScript(() => {
    window.localStorage.setItem('zigbee-mirror-ui-mode', 'advanced')
  })

  await page.goto('/#setup')
  const deviceName = page.getByLabel('Device name')
  await deviceName.fill('Temporary bridge')
  await page.getByRole('button', { name: 'Discard' }).click()
  await expect(deviceName).toHaveValue('Zigbee Mirror')

  if (testInfo.project.name.includes('mobile')) {
    await page.getByRole('button', { name: 'Open menu' }).click()
  }
  await page.locator('.navigation-menu').getByRole('option', { name: 'Network' }).click()
  const hostname = page.getByLabel('Hostname')
  await hostname.fill('temporary-host')
  await page.getByRole('button', { name: 'Discard' }).click()
  await expect(hostname).toHaveValue('')

  if (testInfo.project.name.includes('mobile')) {
    await page.getByRole('button', { name: 'Open menu' }).click()
  }
  await page.locator('.navigation-menu').getByRole('option', { name: 'H2 + Zigbee' }).click()
  await page.getByRole('button', { name: 'H2 transport' }).click()
  const h2Transport = page.getByRole('combobox', { name: 'P4 to H2 transport' })
  await h2Transport.locator('..').click()
  await page.getByRole('option', { name: /Wiring \/ UART/ }).click()
  await page.getByRole('button', { name: 'Discard' }).click()
  await expect(h2Transport).toHaveValue('USB-C / USB Serial-JTAG')
})

test('successful operations use the shared snackbar', async ({ page }) => {
  await page.goto('/#network')
  await page.getByLabel('Hostname').fill('zigbee-mirror-test')
  await page.getByRole('button', { name: 'Save', exact: true }).click()

  const snackbar = page.locator('.v-snackbar')
  await expect(snackbar).toContainText('Network settings saved.')
  await expect(snackbar.getByRole('button', { name: 'Close' })).toBeVisible()
  await expect(page.locator('.v-alert').filter({ hasText: 'Network settings saved.' })).toHaveCount(0)
})

test('advanced network settings keep the existing static IPv4 payload', async ({ page }) => {
  let savedPayload = null
  await page.route('**/api/network', async (route) => {
    if (route.request().method() === 'PUT') {
      savedPayload = route.request().postDataJSON()
      await route.fulfill({
        status: 200,
        contentType: 'application/json',
        body: JSON.stringify({
          status: apiPayloads['/api/network'].status,
          config: { ...savedPayload, restartRequired: false },
        }),
      })
      return
    }
    await route.fulfill({
      status: 200,
      contentType: 'application/json',
      body: JSON.stringify(apiPayloads['/api/network']),
    })
  })
  await page.goto('/#network')

  await expect(page.getByLabel('IPv4 address')).toHaveCount(0)
  await page.getByRole('button', { name: 'Advanced network settings' }).click()
  await page.getByLabel('Use static IPv4').check()
  await page.getByLabel('IPv4 address').fill('192.168.1.42')
  await page.getByLabel('Netmask').fill('255.255.255.0')
  await page.getByLabel('Gateway').fill('192.168.1.1')
  await page.getByLabel('Primary DNS').fill('1.1.1.1')
  await page.getByRole('button', { name: 'Save', exact: true }).click()

  await expect.poll(() => savedPayload).toMatchObject({
    mode: 'static',
    ipv4: {
      address: '192.168.1.42',
      netmask: '255.255.255.0',
      gateway: '192.168.1.1',
    },
    dns: { main: '1.1.1.1' },
  })
})

test('network refresh preserves an unsaved draft', async ({ page }, testInfo) => {
  let networkRequests = 0
  await page.route('**/api/network', async (route) => {
    networkRequests += 1
    await route.fulfill({
      status: 200,
      contentType: 'application/json',
      body: JSON.stringify(apiPayloads['/api/network']),
    })
  })

  await page.goto('/#network')
  const hostnameField = page.getByLabel('Hostname')
  await expect(hostnameField).toHaveValue('')
  await hostnameField.fill('draft-bridge')

  const requestsBeforeRefresh = networkRequests
  await page.getByRole('button', { name: 'Refresh' }).click()
  await expect.poll(() => networkRequests).toBeGreaterThan(requestsBeforeRefresh)
  await expect(hostnameField).toHaveValue('draft-bridge')

  if (testInfo.project.name.includes('mobile')) {
    await page.getByRole('button', { name: 'Open menu' }).click()
  }
  await page.locator('.navigation-menu').getByRole('option', { name: 'Dashboard' }).click()
  const dialog = page.getByRole('dialog', { name: 'Unsaved changes' })
  await expect(dialog).toContainText('Network')
  await dialog.getByRole('button', { name: 'Stay on page' }).click()
  await expect(hostnameField).toHaveValue('draft-bridge')
})

test('MQTT settings load automatically and save secrets write-only', async ({ page }) => {
  let savedPayload = null
  let csrfHeader = null
  await page.route('**/api/mqtt', async (route) => {
    if (route.request().method() === 'PUT') {
      savedPayload = route.request().postDataJSON()
      csrfHeader = route.request().headers()['x-csrf-token']
      await route.fulfill({
        status: 200,
        contentType: 'application/json',
        body: JSON.stringify({
          ok: true,
          config: {
            ...savedPayload,
            passwordConfigured: Boolean(savedPayload.password),
            caCertConfigured: Boolean(savedPayload.caCertPem),
          },
          status: {
            ...apiPayloads['/api/mqtt'].status,
            state: 'connecting',
          },
        }),
      })
      return
    }
    await route.fulfill({
      status: 200,
      contentType: 'application/json',
      body: JSON.stringify(apiPayloads['/api/mqtt']),
    })
  })

  await page.goto('/#mqtt')

  await expect(page.getByRole('heading', { name: 'MQTT' })).toBeVisible()
  await expect(page.getByLabel('Broker hostname or IP address')).toHaveValue('mqtt.local')
  await expect(page.getByLabel('Password', { exact: true })).toHaveValue('')
  await expect(page.getByText('A password is stored. Leave this field empty to keep it.')).toBeVisible()
  expect(await page.evaluate(() => document.documentElement.scrollWidth <= window.innerWidth + 1)).toBe(true)

  await page.getByLabel('Enable MQTT telemetry').check()
  await page.getByLabel('Port').fill('1884')
  await page.getByLabel('Password', { exact: true }).fill('new-secret')
  await page.getByRole('button', { name: 'Advanced MQTT settings' }).click()
  await page.getByLabel('Use TLS').check()
  await page.getByLabel('Custom CA certificate (PEM)').fill('-----BEGIN CERTIFICATE-----\ntest-ca\n-----END CERTIFICATE-----')
  await page.getByLabel('Skip TLS hostname verification').check()
  await page.getByLabel('Base topic').fill('zigbee-mirror/test-bridge')
  await page.getByRole('button', { name: 'Save and connect' }).click()

  await expect.poll(() => savedPayload).toMatchObject({
    enabled: true,
    host: 'mqtt.local',
    port: 1884,
    password: 'new-secret',
    tls: true,
    caCertPem: '-----BEGIN CERTIFICATE-----\ntest-ca\n-----END CERTIFICATE-----',
    skipHostnameCheck: true,
    discoveryPrefix: 'homeassistant',
    baseTopic: 'zigbee-mirror/test-bridge',
  })
  expect(csrfHeader).toBe('playwright-token')
  await expect(page.locator('.v-snackbar')).toContainText('MQTT settings saved. Connecting to the broker.')
})

test('MQTT automatic refresh preserves an unsaved draft', async ({ page }, testInfo) => {
  await page.addInitScript(() => {
    window.localStorage.setItem('zigbee-mirror-refresh-interval', '5000')
  })

  let mqttRequests = 0
  await page.route('**/api/mqtt', async (route) => {
    mqttRequests += 1
    await route.fulfill({
      status: 200,
      contentType: 'application/json',
      body: JSON.stringify({
        ...apiPayloads['/api/mqtt'],
        status: {
          ...apiPayloads['/api/mqtt'].status,
          publishCount: mqttRequests,
        },
      }),
    })
  })

  await page.goto('/#mqtt')
  const hostField = page.getByLabel('Broker hostname or IP address')
  await expect(hostField).toHaveValue('mqtt.local')
  await hostField.fill('draft-broker.local')

  const requestsBeforeRefresh = mqttRequests
  await expect.poll(() => mqttRequests, { timeout: 7000 }).toBeGreaterThan(requestsBeforeRefresh)
  await expect(hostField).toHaveValue('draft-broker.local')

  if (testInfo.project.name.includes('mobile')) {
    await page.getByRole('button', { name: 'Open menu' }).click()
  }
  await page.locator('.navigation-menu').getByRole('option', { name: 'Dashboard' }).click()
  const dialog = page.getByRole('dialog', { name: 'Unsaved changes' })
  await expect(dialog).toContainText('MQTT')
  await dialog.getByRole('button', { name: 'Stay on page' }).click()
  await expect(hostField).toHaveValue('draft-broker.local')
})

test('network save offers restart now or later when required', async ({ page }) => {
  let restartRequests = 0
  await page.route('**/api/network', async (route) => {
    if (route.request().method() === 'PUT') {
      const payload = route.request().postDataJSON()
      await route.fulfill({
        status: 200,
        contentType: 'application/json',
        body: JSON.stringify({
          status: apiPayloads['/api/network'].status,
          config: { ...payload, restartRequired: true },
        }),
      })
      return
    }
    await route.fulfill({
      status: 200,
      contentType: 'application/json',
      body: JSON.stringify(apiPayloads['/api/network']),
    })
  })
  await page.route('**/api/p4/restart', async (route) => {
    restartRequests += 1
    await route.fulfill({ status: 200, contentType: 'application/json', body: JSON.stringify({ ok: true }) })
  })
  await page.goto('/#network')

  await page.getByLabel('Hostname').fill('zigbee-mirror-restart')
  await page.getByRole('button', { name: 'Save', exact: true }).click()

  const restartDialog = page.getByRole('dialog', { name: 'Restart P4 now?' })
  await expect(restartDialog).toBeVisible()
  expect(restartRequests).toBe(0)
  await restartDialog.getByRole('button', { name: 'Later' }).click()
  expect(restartRequests).toBe(0)

  await page.locator('#main-content').getByRole('button', { name: 'Restart now' }).click()
  await restartDialog.getByRole('button', { name: 'Restart now' }).click()
  await expect.poll(() => restartRequests).toBe(1)
})

test('locale follows the browser and can be changed persistently', async ({ page }) => {
  await page.addInitScript(() => {
    Object.defineProperty(window.navigator, 'languages', { configurable: true, get: () => ['cs-CZ', 'en-US'] })
    Object.defineProperty(window.navigator, 'language', { configurable: true, get: () => 'cs-CZ' })
  })

  await page.goto('/#overview')

  await expect(page.locator('html')).toHaveAttribute('lang', 'cs')
  await expect(page.locator('.navigation-menu [aria-current="page"]')).toContainText('Přehled')

  await page.getByRole('button', { name: 'Uživatelské předvolby' }).click()
  await page.getByLabel('Jazyk').locator('..').click()
  await page.getByRole('option', { name: 'Angličtina' }).click()

  await expect(page.locator('html')).toHaveAttribute('lang', 'en')
  await expect(page.locator('.navigation-menu [aria-current="page"]')).toContainText('Dashboard')

  await page.reload()
  await expect(page.locator('html')).toHaveAttribute('lang', 'en')
  await expect(page.locator('.navigation-menu [aria-current="page"]')).toContainText('Dashboard')
})

test('preferences are centralized and persist after reload', async ({ page }) => {
  await page.goto('/#overview')

  await page.getByRole('button', { name: 'User preferences' }).click()
  await expect(page.getByLabel('Automatic refresh')).toHaveValue('Every 10 seconds')

  await page.getByLabel('Theme').locator('..').click()
  await page.getByRole('option', { name: 'Dark' }).click()
  await page.getByLabel('UI level').locator('..').click()
  await page.getByRole('option', { name: 'Debug' }).click()
  await page.getByLabel('Automatic refresh').locator('..').click()
  await page.getByRole('option', { name: 'Every 30 seconds' }).click()

  await expect(page.locator('html')).toHaveClass(/v-theme--dark/)
  await expect.poll(() => page.evaluate(() => ({
    theme: window.localStorage.getItem('zigbee-mirror-theme'),
    uiMode: window.localStorage.getItem('zigbee-mirror-ui-mode'),
    refresh: window.localStorage.getItem('zigbee-mirror-refresh-interval'),
  }))).toEqual({ theme: 'dark', uiMode: 'debug', refresh: '30000' })

  await page.reload()
  await expect(page.locator('html')).toHaveClass(/v-theme--dark/)
  await expect(page.locator('.navigation-menu').getByRole('option', { name: 'Diagnostics' })).toHaveCount(1)
})

test('automatic refresh pauses while the tab is hidden', async ({ page }) => {
  await page.addInitScript(() => {
    window.localStorage.setItem('zigbee-mirror-refresh-interval', '5000')
  })

  let healthRequests = 0
  let configRequests = 0
  await page.route('**/api/health', async (route) => {
    healthRequests += 1
    await route.fulfill({
      status: 200,
      contentType: 'application/json',
      body: JSON.stringify(apiPayloads['/api/health']),
    })
  })
  await page.route('**/api/config', async (route) => {
    configRequests += 1
    await route.fulfill({
      status: 200,
      contentType: 'application/json',
      body: JSON.stringify(apiPayloads['/api/config']),
    })
  })

  await page.goto('/#overview')
  await expect(page.getByRole('heading', { name: 'Dashboard' })).toBeVisible()
  const visibleRequestCount = healthRequests
  const initialConfigRequestCount = configRequests
  await expect.poll(() => healthRequests, { timeout: 7000 }).toBeGreaterThan(visibleRequestCount)
  expect(configRequests).toBe(initialConfigRequestCount)

  await page.evaluate(() => {
    Object.defineProperty(document, 'hidden', { configurable: true, value: true })
    document.dispatchEvent(new Event('visibilitychange'))
  })
  const hiddenRequestCount = healthRequests
  await page.waitForTimeout(5500)
  expect(healthRequests).toBe(hiddenRequestCount)
})

test('authentication screen uses the detected locale', async ({ page }) => {
  await page.addInitScript(() => {
    Object.defineProperty(window.navigator, 'languages', { configurable: true, get: () => ['cs-CZ'] })
    Object.defineProperty(window.navigator, 'language', { configurable: true, get: () => 'cs-CZ' })
  })
  await page.route('**/api/auth/status', async (route) => {
    await route.fulfill({
      status: 200,
      contentType: 'application/json',
      body: JSON.stringify({
        configured: true,
        authenticated: false,
        csrfToken: 'playwright-token',
        passwordMinLength: 8,
      }),
    })
  })

  await page.goto('/#overview')

  await expect(page.getByRole('heading', { name: 'Přihlášení' })).toBeVisible()
  await expect(page.getByLabel('Heslo správce')).toBeVisible()
  await expect(page.getByRole('button', { name: 'Přihlášení' })).toBeVisible()
})

test('setup page renders the guided installation workflow', async ({ page }, testInfo) => {
  await page.goto('/#setup')

  await expect(page.getByRole('heading', { name: 'Setup' })).toBeVisible()
  await expect(page.locator('.v-stepper-item')).toHaveCount(4)
  await expect(page.getByRole('heading', { name: 'Connect Home Assistant' })).toBeVisible()
  await expect(page.getByRole('button', { name: 'Save and test' })).toBeVisible()
  await expect(page.getByRole('button', { name: 'Continue' })).toBeDisabled()
  if (testInfo.project.name.includes('mobile')) {
    await expect(page.locator('.v-stepper')).toHaveClass(/v-stepper--mobile/)
  }
})

test('bridge status list stays consistent across pages', async ({ page }) => {
  const sharedStatuses = [
    'Home Assistant: Connected',
    'H2 radio: Online',
    'Zigbee: Connected',
  ]

  for (const route of ['overview', 'devices']) {
    await page.goto(`/#${route}`)
    for (const status of sharedStatuses) {
      await expect(page.getByLabel(status)).toBeVisible()
    }
  }

  await page.goto('/#overview')
  await expect(page.getByLabel('P4 host: Online')).toBeVisible()
  await expect(page.locator('.dashboard-summary-card__bar')).toHaveCount(0)
  await expect(page.getByRole('button', { name: 'Runtime details' })).toHaveCount(0)
})

test('dashboard runtime details use advanced disclosure', async ({ page }) => {
  await page.addInitScript(() => {
    window.localStorage.setItem('zigbee-mirror-ui-mode', 'advanced')
  })

  await page.goto('/#overview')

  const runtimeDetails = page.getByRole('button', { name: 'Runtime details' })
  await expect(runtimeDetails).toBeVisible()
  await expect(page.getByRole('cell', { name: '0.1.0+playwright' })).toHaveCount(0)
  await runtimeDetails.click()
  await expect(page.getByRole('cell', { name: '0.1.0+playwright' }).first()).toBeVisible()
})

test('setup advanced connection can expand and toggle hostname switch', async ({ page }) => {
  await page.goto('/#setup')

  await page.getByRole('button', { name: 'Advanced connection' }).click()
  const checkbox = page.getByRole('checkbox', { name: 'Skip hostname check' })
  const switchTrack = page.locator('.v-switch').filter({ has: checkbox }).locator('.v-switch__track')

  await expect(checkbox).toBeVisible()
  await expect(switchTrack).toBeVisible()
  await expect(checkbox).not.toBeChecked()
  await checkbox.check()
  await expect(checkbox).toBeChecked()
})

test('firmware configuration backup input has visible prepend affordance', async ({ page }) => {
  await page.goto('/#firmware')

  await page.getByRole('tab', { name: 'Configuration' }).click()
  await expect(page.locator('.v-window-item--active .v-file-input .v-input__prepend .v-icon svg')).toBeVisible()
  await expect(page.getByRole('button', { name: 'Configuration backup file', exact: true })).toBeAttached()
})

test('signed online update keeps channel settings and installation behind confirmation', async ({ page }) => {
  const requests = []
  let updateState = structuredClone(apiPayloads['/api/update'])
  await page.route('**/api/update', async (route) => {
    const request = route.request()
    const body = request.postDataJSON?.() ?? null
    requests.push({ method: request.method(), body })
    if (request.method() === 'PUT') {
      updateState = { ...updateState, ...body, available: null, message: null }
    }
    await route.fulfill({
      status: request.method() === 'POST' ? 202 : 200,
      contentType: 'application/json',
      body: JSON.stringify(updateState),
    })
  })

  await page.goto('/#firmware')
  await expect(page.getByRole('heading', { name: 'Signed online updates' })).toBeVisible()
  await expect(page.getByText('Signed stable test release.')).toBeVisible()
  await expect(page.getByRole('button', { name: 'Force install', exact: true })).toHaveCount(0)

  await page.getByLabel('Release channel').locator('..').click()
  await page.getByRole('option', { name: 'Beta' }).click()
  await expect.poll(() => requests.some(({ method, body }) => method === 'PUT' && body?.channel === 'beta')).toBe(true)

  updateState = structuredClone(apiPayloads['/api/update'])
  await page.reload()
  await page.getByRole('button', { name: 'Install update' }).click()
  const dialog = page.getByRole('dialog', { name: 'Install signed firmware update?' })
  await expect(dialog).toContainText('0.2.0')
  expect(requests.some(({ method, body }) => method === 'POST' && body?.action === 'install')).toBe(false)
  await dialog.getByRole('button', { name: 'Install update' }).click()
  await expect.poll(() => requests.some(({ method, body }) => method === 'POST' && body?.action === 'install')).toBe(true)
})

test('advanced firmware mode confirms a forced signed installation', async ({ page }) => {
  await page.addInitScript(() => {
    window.localStorage.setItem('zigbee-mirror-ui-mode', 'advanced')
  })

  const requests = []
  const updateState = structuredClone(apiPayloads['/api/update'])
  updateState.current = { p4: '0.3.0', h2: '0.3.0' }
  updateState.available = {
    ...updateState.available,
    p4: { ...updateState.available.p4, updateAvailable: false },
    h2: { ...updateState.available.h2, updateAvailable: false },
  }
  updateState.message = 'P4 and H2 are up to date'

  await page.route('**/api/update', async (route) => {
    const request = route.request()
    requests.push({ method: request.method(), body: request.postDataJSON?.() ?? null })
    await route.fulfill({
      status: request.method() === 'POST' ? 202 : 200,
      contentType: 'application/json',
      body: JSON.stringify(updateState),
    })
  })

  await page.goto('/#firmware')
  await expect(page.getByRole('button', { name: 'Install update', exact: true })).toBeDisabled()
  await page.getByRole('button', { name: 'Force install', exact: true }).click()

  const dialog = page.getByRole('dialog', { name: 'Force install signed firmware?' })
  await expect(dialog).toContainText('0.2.0')
  await expect(dialog).toContainText('same as or older')
  expect(requests.some(({ method, body }) => method === 'POST' && body?.force === true)).toBe(false)

  await dialog.getByRole('button', { name: 'Force install', exact: true }).click()
  await expect.poll(() => requests.some(({ method, body }) => (
    method === 'POST' && body?.action === 'install' && body?.force === true
  ))).toBe(true)
})

test('P4 firmware presents missing OTA metadata as a running application', async ({ page }) => {
  await page.route('**/api/ota/status', async (route) => {
    await route.fulfill({
      status: 200,
      contentType: 'application/json',
      body: JSON.stringify({
        ...apiPayloads['/api/ota/status'],
        state: 'unavailable',
      }),
    })
  })

  await page.goto('/#firmware')
  await page.getByRole('tab', { name: 'P4 firmware' }).click()

  await expect(page.getByText('Running', { exact: true })).toBeVisible()
  await expect(page.getByText(/OTA state not recorded/)).toBeVisible()
  await expect(page.getByText('Unavailable', { exact: true })).toHaveCount(0)
})

test('P4 firmware upload requires confirmation and keeps the OTA endpoint', async ({ page }) => {
  let uploadRequests = 0
  await page.route('**/api/ota/p4', async (route) => {
    uploadRequests += 1
    await route.fulfill({ status: 200, contentType: 'application/json', body: JSON.stringify({ ok: true }) })
  })
  await page.goto('/#firmware')
  await page.getByRole('tab', { name: 'P4 firmware' }).click()

  await page.locator('input[type="file"]').setInputFiles({
    name: 'firmware.p4.bin',
    mimeType: 'application/octet-stream',
    buffer: Buffer.from('p4-firmware'),
  })
  await page.getByRole('button', { name: 'Upload to P4' }).click()

  const dialog = page.getByRole('dialog', { name: 'Upload firmware to P4?' })
  await expect(dialog).toContainText('firmware.p4.bin')
  expect(uploadRequests).toBe(0)
  await dialog.getByRole('button', { name: 'Upload firmware' }).click()
  await expect.poll(() => uploadRequests).toBe(1)
})

test('H2 firmware upload requires confirmation and keeps the flasher endpoint', async ({ page }) => {
  let uploadRequests = 0
  await page.route('**/api/firmware/h2', async (route) => {
    uploadRequests += 1
    await route.fulfill({ status: 200, contentType: 'application/json', body: JSON.stringify({ ok: true }) })
  })
  await page.goto('/#firmware')
  await page.getByRole('tab', { name: 'H2 firmware' }).click()

  await page.locator('.v-window-item--active input[type="file"]').setInputFiles({
    name: 'firmware.h2.bin',
    mimeType: 'application/octet-stream',
    buffer: Buffer.from('h2-firmware'),
  })
  await page.getByRole('button', { name: 'Flash H2' }).click()

  const dialog = page.getByRole('dialog', { name: 'Flash firmware to H2?' })
  await expect(dialog).toContainText('firmware.h2.bin')
  expect(uploadRequests).toBe(0)
  await dialog.getByRole('button', { name: 'Upload firmware' }).click()
  await expect.poll(() => uploadRequests).toBe(1)
})

test('configuration restore requires confirmation before replacing settings', async ({ page }) => {
  await page.goto('/#firmware')
  await page.getByRole('tab', { name: 'Configuration' }).click()

  let restoreRequests = 0
  let restoredMqtt = null
  await page.route('**/api/config', async (route) => {
    if (route.request().method() === 'PUT') restoreRequests += 1
    await route.fulfill({
      status: 200,
      contentType: 'application/json',
      body: JSON.stringify(apiPayloads['/api/config']),
    })
  })
  await page.route('**/api/mqtt', async (route) => {
    if (route.request().method() === 'PUT') {
      restoredMqtt = route.request().postDataJSON()
    }
    await route.fulfill({
      status: 200,
      contentType: 'application/json',
      body: JSON.stringify(apiPayloads['/api/mqtt']),
    })
  })
  await page.locator('.v-window-item--active input[type="file"]').setInputFiles({
    name: 'bridge-backup.json',
    mimeType: 'application/json',
    buffer: Buffer.from(JSON.stringify({
      config: {
        bridge: {
          deviceName: 'Restored bridge',
          ha: { url: 'https://homeassistant.local:8123' },
          mappings: [],
        },
        mqtt: {
          enabled: true,
          host: 'mqtt.restore.local',
          port: 8883,
          tls: true,
          password: 'restored-secret',
          discoveryPrefix: 'homeassistant',
          baseTopic: '',
          heartbeatSeconds: 60,
        },
      },
    })),
  })
  await page.getByRole('button', { name: 'Restore configuration' }).click()

  const dialog = page.getByRole('dialog', { name: 'Restore configuration?' })
  await expect(dialog).toContainText('bridge-backup.json')
  expect(restoreRequests).toBe(0)
  await dialog.getByRole('button', { name: 'Restore configuration' }).click()
  await expect.poll(() => restoreRequests).toBe(1)
  await expect.poll(() => restoredMqtt).toMatchObject({
    enabled: true,
    host: 'mqtt.restore.local',
    password: 'restored-secret',
  })
})

test('setup completes only after all guided checks pass', async ({ page }) => {
  let setupCompleted = false
  await page.route('**/api/config', async (route) => {
    if (route.request().method() === 'PUT') {
      const request = route.request().postDataJSON()
      setupCompleted = setupCompleted || request.setupCompleted === true
    }

    await route.fulfill({
      status: 200,
      contentType: 'application/json',
      body: JSON.stringify({
        ...apiPayloads['/api/config'],
        setupRequired: !setupCompleted,
        config: {
          ...apiPayloads['/api/config'].config,
          setupCompleted,
        },
      }),
    })
  })

  await page.goto('/#setup')
  await page.getByRole('button', { name: 'Save and test' }).click()
  await expect(page.getByText('Home Assistant connection verified', { exact: true })).toBeVisible()
  await page.getByRole('region', { name: 'Connect Home Assistant' }).getByRole('button', { name: 'Continue' }).click()

  await expect(page.getByRole('heading', { name: 'Check H2 radio' })).toBeVisible()
  await page.getByRole('region', { name: 'Check H2 radio' }).getByRole('button', { name: 'Continue' }).click()
  await expect(page.getByRole('heading', { name: 'Check Zigbee' })).toBeVisible()
  await page.getByRole('region', { name: 'Check Zigbee' }).getByRole('button', { name: 'Continue' }).click()

  await expect(page.getByRole('heading', { name: 'Review installation' })).toBeVisible()
  await page.getByRole('button', { name: 'Complete setup' }).click()
  await expect(page).toHaveURL(/#mappings$/)
  await expect(page.getByRole('heading', { name: 'Mappings' })).toBeVisible()
  expect(setupCompleted).toBe(true)
})

test('skipping a guided check leaves setup incomplete', async ({ page }) => {
  const configWrites = []
  await page.route('**/api/config', async (route) => {
    if (route.request().method() === 'PUT') {
      configWrites.push(route.request().postDataJSON())
    }
    await route.fulfill({
      status: 200,
      contentType: 'application/json',
      body: JSON.stringify({
        ...apiPayloads['/api/config'],
        setupRequired: true,
        config: {
          ...apiPayloads['/api/config'].config,
          setupCompleted: false,
        },
      }),
    })
  })

  await page.goto('/#setup')
  await page.getByRole('button', { name: 'Save and test' }).click()
  await expect(page.getByText('Home Assistant connection verified', { exact: true })).toBeVisible()
  await page.getByRole('region', { name: 'Connect Home Assistant' }).getByRole('button', { name: 'Continue' }).click()
  await page.getByRole('region', { name: 'Check H2 radio' }).getByRole('button', { name: 'Skip for now' }).click()
  await page.getByRole('region', { name: 'Check Zigbee' }).getByRole('button', { name: 'Continue' }).click()

  await expect(page.getByText('Setup will remain incomplete', { exact: true })).toBeVisible()
  await page.getByRole('button', { name: 'Continue to mappings' }).click()
  await expect(page).toHaveURL(/#mappings$/)
  expect(configWrites.some((payload) => payload.setupCompleted === true)).toBe(false)
})

test('advanced mode exposes a confirmed upgrade fallback', async ({ page }) => {
  await page.addInitScript(() => {
    window.localStorage.setItem('zigbee-mirror-ui-mode', 'advanced')
  })
  await page.route('**/api/config', async (route) => {
    await route.fulfill({
      status: 200,
      contentType: 'application/json',
      body: JSON.stringify({
        ...apiPayloads['/api/config'],
        setupRequired: true,
        config: {
          ...apiPayloads['/api/config'].config,
          setupCompleted: false,
        },
      }),
    })
  })

  const configLoaded = page.waitForResponse((response) => (
    new URL(response.url()).pathname === '/api/config' && response.request().method() === 'GET'
  ))
  await page.goto('/#setup')
  await configLoaded
  await page.getByRole('button', { name: 'Additional setup options' }).click()
  const fallbackButton = page.getByRole('button', { name: 'Mark setup as complete', exact: true })
  await expect(fallbackButton).toBeVisible()
  await expect(fallbackButton).toBeEnabled()
  await fallbackButton.click()

  const dialog = page.getByRole('dialog', { name: 'Mark setup as complete?' })
  await expect(dialog).toBeVisible()
  await expect(dialog.getByText('This bypasses the H2 and Zigbee checks.')).toBeVisible()
  await expect(dialog.getByRole('button', { name: 'Mark setup as complete' })).toBeVisible()
})

test('H2 and Zigbee standard mode focuses on one recommended action', async ({ page }) => {
  await page.goto('/#connections')

  await expect(page.getByRole('heading', { name: 'H2 + Zigbee' })).toBeVisible()
  await expect(page.getByLabel('H2 radio: Online')).toBeVisible()
  await expect(page.getByLabel('Zigbee: Connected')).toBeVisible()
  await expect(page.getByRole('button', { name: 'Reannounce', exact: true })).toBeVisible()
  await expect(page.getByRole('button', { name: 'H2 transport' })).toHaveCount(0)
  await expect(page.getByRole('button', { name: 'Scan networks' })).toHaveCount(0)
})

test('H2 and Zigbee advanced mode discloses transport and diagnostics', async ({ page }) => {
  await page.addInitScript(() => {
    window.localStorage.setItem('zigbee-mirror-ui-mode', 'advanced')
  })

  await page.goto('/#connections')

  await expect(page.getByRole('button', { name: 'H2 transport' })).toBeVisible()
  await expect(page.getByRole('button', { name: 'Zigbee diagnostics' })).toBeVisible()
  await expect(page.getByRole('button', { name: 'H2 runtime details' })).toBeVisible()
  await expect(page.getByRole('button', { name: 'Scan networks' })).toHaveCount(0)

  await page.getByRole('button', { name: 'Zigbee diagnostics' }).click()
  await expect(page.getByRole('button', { name: 'Scan networks' })).toBeVisible()

  await page.getByRole('button', { name: 'H2 transport' }).click()
  await expect(page.getByLabel('P4 to H2 transport')).toHaveValue('USB-C / USB Serial-JTAG')
})

test('H2 debug raw state stays inside a constrained content area', async ({ page }) => {
  await page.addInitScript(() => {
    window.localStorage.setItem('zigbee-mirror-ui-mode', 'debug')
  })
  await page.route('**/api/h2/status', async (route) => {
    await route.fulfill({
      status: 200,
      contentType: 'application/json',
      body: JSON.stringify({
        ...apiPayloads['/api/h2/status'],
        diagnosticValue: 'x'.repeat(320),
      }),
    })
  })
  await page.setViewportSize({ width: 1078, height: 900 })

  await page.goto('/#connections')

  await expect(page.getByText('Raw H2 link state', { exact: true })).toBeVisible()
  await expect(page.getByText('Raw H2 runtime state', { exact: true })).toBeVisible()
  const columnBoxes = await page.locator('.debug-raw-column').evaluateAll((columns) => (
    columns.map((column) => {
      const box = column.getBoundingClientRect()
      return { left: box.left, right: box.right }
    })
  ))
  for (const box of columnBoxes) {
    expect(box.left).toBeGreaterThanOrEqual(0)
    expect(box.right).toBeLessThanOrEqual(1078)
  }
  const horizontalOverflow = await page.evaluate(
    () => document.documentElement.scrollWidth - document.documentElement.clientWidth,
  )
  expect(horizontalOverflow).toBeLessThanOrEqual(0)
})

test('disconnecting Zigbee requires confirmation before sending leave', async ({ page }) => {
  let leaveRequests = 0
  await page.route('**/api/zigbee?action=leave', async (route) => {
    leaveRequests += 1
    await route.fulfill({
      status: 200,
      contentType: 'application/json',
      body: JSON.stringify({ ok: true, message: 'Zigbee disconnected.' }),
    })
  })

  await page.goto('/#connections')
  await page.getByRole('button', { name: 'More Zigbee actions' }).click()
  await page.getByText('Disconnect', { exact: true }).click()

  const dialog = page.getByRole('dialog', { name: 'Disconnect from Zigbee?' })
  await expect(dialog).toBeVisible()
  expect(leaveRequests).toBe(0)
  await dialog.getByRole('button', { name: 'Cancel' }).click()
  expect(leaveRequests).toBe(0)

  await page.getByRole('button', { name: 'More Zigbee actions' }).click()
  await page.getByText('Disconnect', { exact: true }).click()
  await page.getByRole('dialog', { name: 'Disconnect from Zigbee?' }).getByRole('button', { name: 'Disconnect' }).click()
  await expect.poll(() => leaveRequests).toBe(1)
})

test('recommended pairing action keeps the existing Zigbee API contract', async ({ page }) => {
  let pairRequests = 0
  await page.route('**/api/h2/status', async (route) => {
    await route.fulfill({
      status: 200,
      contentType: 'application/json',
      body: JSON.stringify({
        ...apiPayloads['/api/h2/status'],
        zigbee: {
          ...apiPayloads['/api/h2/status'].zigbee,
          joined: false,
          pairingRequested: pairRequests > 0,
        },
      }),
    })
  })
  await page.route('**/api/zigbee?action=pair', async (route) => {
    pairRequests += 1
    await route.fulfill({
      status: 200,
      contentType: 'application/json',
      body: JSON.stringify({ ok: true, message: 'Pairing started.' }),
    })
  })

  await page.goto('/#connections')

  const pairButton = page.getByRole('button', { name: 'Pair Zigbee' })
  await expect(pairButton).toBeEnabled()
  await pairButton.click()
  await expect.poll(() => pairRequests).toBe(1)
  await expect(page.getByText('Pairing is in progress')).toBeVisible()
})

test('advanced transport save keeps the existing H2 link API contract', async ({ page }) => {
  let savedTransport = null
  await page.addInitScript(() => {
    window.localStorage.setItem('zigbee-mirror-ui-mode', 'advanced')
  })
  await page.route('**/api/h2/link-config', async (route) => {
    if (route.request().method() === 'PUT') {
      savedTransport = route.request().postDataJSON().transport
    }
    await route.fulfill({
      status: 200,
      contentType: 'application/json',
      body: JSON.stringify({
        ...apiPayloads['/api/h2/link-config'],
        transport: savedTransport || apiPayloads['/api/h2/link-config'].transport,
        requiresRestart: Boolean(savedTransport),
      }),
    })
  })

  await page.goto('/#connections')
  await page.getByRole('button', { name: 'H2 transport' }).click()
  await page.getByLabel('P4 to H2 transport').locator('..').click()
  await page.getByRole('option', { name: /Wiring \/ UART/ }).click()
  await page.getByRole('button', { name: 'Save', exact: true }).click()

  await expect.poll(() => savedTransport).toBe('uart_gpio')
})

test('devices keep technical details and control in a secondary expansion', async ({ page }) => {
  await page.goto('/#devices')

  await expect(page.getByRole('heading', { name: 'Devices' })).toBeVisible()
  await expect(page.getByLabel('Home Assistant: Connected')).toBeVisible()
  await expect(page.getByLabel('H2 radio: Online')).toBeVisible()
  await expect(page.getByLabel('Zigbee: Connected')).toBeVisible()
  const deviceRow = page.getByRole('button', { name: /Demo light/ })
  await expect(deviceRow).toContainText('Light')
  await expect(deviceRow).toContainText('Available')
  await expect(deviceRow).toContainText('On')
  await expect(page.getByRole('button', { name: 'Turn off Demo light' })).toHaveCount(0)

  await deviceRow.click()

  await expect(page.getByText('light.demo', { exact: true })).toBeVisible()
  await expect(page.getByText('H2 reported state', { exact: true })).toBeVisible()
  await expect(page.getByText('In sync', { exact: true })).toBeVisible()
  await expect(page.getByRole('button', { name: 'Turn off Demo light' })).toBeVisible()
  await expect(page.getByText('Zigbee value', { exact: true })).toHaveCount(0)
})

test('devices needing attention are sorted before available devices', async ({ page }) => {
  await page.route('**/api/devices', async (route) => {
    await route.fulfill({
      status: 200,
      contentType: 'application/json',
      body: JSON.stringify({
        ...apiPayloads['/api/devices'],
        count: 2,
        devices: [
          ...apiPayloads['/api/devices'].devices,
          {
            endpointId: 2,
            domain: 'switch',
            name: 'Unavailable plug',
            entityId: 'switch.unavailable_plug',
            state: 'unavailable',
            available: false,
            controllable: true,
            ha: { ok: true },
          },
        ],
      }),
    })
  })

  await page.goto('/#devices')

  const deviceRows = page.locator('.v-expansion-panel-title')
  await expect(deviceRows).toHaveCount(2)
  await expect(deviceRows.first()).toContainText('Unavailable plug')
  await expect(deviceRows.nth(1)).toContainText('Demo light')
})

test('devices surface a fresh H2 state that differs from Home Assistant', async ({ page }) => {
  await page.route('**/api/devices', async (route) => {
    const synchronizedDevice = apiPayloads['/api/devices'].devices[0]
    await route.fulfill({
      status: 200,
      contentType: 'application/json',
      body: JSON.stringify({
        ...apiPayloads['/api/devices'],
        count: 2,
        devices: [
          synchronizedDevice,
          {
            ...synchronizedDevice,
            endpointId: 2,
            name: 'Mismatched light',
            entityId: 'light.mismatched',
            zigbee: {
              ...synchronizedDevice.zigbee,
              state: 'off',
              on: false,
              synchronized: false,
            },
          },
        ],
      }),
    })
  })

  await page.goto('/#devices')

  const deviceRows = page.locator('.v-expansion-panel-title')
  await expect(deviceRows.first()).toContainText('Mismatched light')
  await deviceRows.first().click()
  await expect(page.getByText('Out of sync', { exact: true })).toBeVisible()
})

test('diagnostics console uses a native fullscreen dialog', async ({ page }) => {
  await page.addInitScript(() => {
    window.localStorage.setItem('zigbee-mirror-ui-mode', 'debug')
  })

  await page.goto('/#diagnostics')

  await expect(page.getByRole('heading', { name: 'Diagnostics' })).toBeVisible()
  await expect(page.getByRole('tab', { name: 'Console' })).toHaveAttribute('aria-selected', 'true')
  await page.getByRole('button', { name: 'Open console fullscreen' }).click()

  const dialog = page.getByRole('dialog', { name: 'P4 Web Console' })
  await expect(dialog).toBeVisible()
  await expect(dialog).toHaveClass(/v-dialog--fullscreen/)

  await page.keyboard.press('Escape')
  await expect(dialog).toBeHidden()
})

test('diagnostics keeps technical payloads in the Raw data view', async ({ page }) => {
  await page.addInitScript(() => {
    window.localStorage.setItem('zigbee-mirror-ui-mode', 'debug')
  })

  await page.goto('/#diagnostics')
  await page.getByRole('tab', { name: 'Raw data' }).click()

  const main = page.getByRole('main')
  const networkPanel = main.getByRole('button', { name: 'Network' })
  await expect(networkPanel).toHaveCount(1)
  await networkPanel.click()
  await expect(main.getByText('192.168.1.20')).toBeVisible()
})

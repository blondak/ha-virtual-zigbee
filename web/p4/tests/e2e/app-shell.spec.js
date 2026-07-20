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
          entityType: 'light',
          entityId: 'light.demo',
          label: 'Demo light',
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
  '/api/h2/link-config': {
    transport: 'usb_serial_jtag',
    activeTransport: 'usb_serial_jtag',
    requiresRestart: false,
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
  await expect.poll(() => navigation.locator('.v-list-subheader').allTextContents()).toEqual([
    'Operations',
    'Configuration',
    'Maintenance',
  ])
  await expect(navigation.getByRole('option', { name: 'Diagnostics' })).toHaveCount(0)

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
  await expect(navigation.getByText('Run setup again', { exact: true })).toHaveCount(0)
})

test('unsaved mappings guard navigation and browser reload', async ({ page }, testInfo) => {
  await page.goto('/#mappings')
  const nameField = page.getByLabel('Name')
  await expect(nameField).toHaveValue('')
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

test('editable forms provide a local discard action', async ({ page }, testInfo) => {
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
  await page.getByRole('button', { name: /Wiring \/ UART \+ GPIO/ }).click()
  await page.getByRole('button', { name: 'Discard' }).click()
  await expect(page.getByRole('button', { name: /USB-C \/ USB Serial-JTAG/ })).toHaveAttribute('aria-pressed', 'true')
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

test('bridge status cards stay consistent across pages', async ({ page }) => {
  const sharedStatuses = [
    'Home Assistant: Connected',
    'H2 radio: Online',
    'Zigbee: connected',
  ]

  for (const route of ['overview', 'devices']) {
    await page.goto(`/#${route}`)
    for (const status of sharedStatuses) {
      await expect(page.getByRole('article', { name: status })).toBeVisible()
    }
  }

  await page.goto('/#overview')
  await expect(page.getByRole('article', { name: 'P4 host: Online' })).toBeVisible()
})

test('setup advanced connection can expand and toggle hostname checkbox', async ({ page }) => {
  await page.goto('/#setup')

  await page.getByRole('button', { name: 'Advanced connection' }).click()
  const checkbox = page.getByRole('checkbox', { name: 'Skip hostname check' })
  const visualIcon = page.locator('.v-checkbox .v-selection-control__input svg')

  await expect(checkbox).toBeVisible()
  await expect(visualIcon).toBeVisible()
  await expect(checkbox).not.toBeChecked()
  const uncheckedIcon = await visualIcon.evaluate((element) => element.innerHTML)
  await checkbox.check()
  await expect(checkbox).toBeChecked()
  const checkedIcon = await visualIcon.evaluate((element) => element.innerHTML)
  expect(checkedIcon).not.toBe(uncheckedIcon)
})

test('setup backup file input has visible prepend affordance', async ({ page }) => {
  await page.goto('/#setup')

  await page.getByRole('button', { name: 'Additional setup options' }).click()
  await expect(page.locator('.v-file-input .v-input__prepend .v-icon svg')).toBeVisible()
  await expect(page.getByRole('button', { name: 'Backup file', exact: true })).toBeAttached()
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

  await page.goto('/#setup')
  await page.getByRole('button', { name: 'Additional setup options' }).click()
  await page.getByRole('button', { name: 'Mark setup as complete' }).click()

  const dialog = page.getByRole('dialog', { name: 'Mark setup as complete?' })
  await expect(dialog).toBeVisible()
  await expect(dialog.getByText('This bypasses the H2 and Zigbee checks.')).toBeVisible()
  await expect(dialog.getByRole('button', { name: 'Mark setup as complete' })).toBeVisible()
})

test('devices page uses dashboard-style state cards', async ({ page }) => {
  await page.goto('/#devices')

  await expect(page.getByRole('heading', { name: 'Devices' })).toBeVisible()
  await expect(page.getByRole('region', { name: 'Device summary' }).locator('.dashboard-summary-card')).toHaveCount(5)
  await expect(page.getByRole('article', { name: 'Home Assistant: Connected' })).toBeVisible()
  await expect(page.getByRole('article', { name: 'H2 radio: Online' })).toBeVisible()
  await expect(page.getByRole('article', { name: 'Zigbee: connected' })).toBeVisible()
  await expect(page.locator('.device-state-card')).toHaveCount(1)
  await expect(page.locator('.device-state-card')).toContainText('Demo light')
  await expect(page.getByRole('button', { name: 'Turn off Demo light' })).toBeVisible()
})

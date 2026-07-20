# P4 Web UI Refactoring Plan

## Goals

- Simplify the primary workflows while preserving API contracts and domain behavior.
- Keep Vuetify 4 as the UI framework and prefer its native layout, form, feedback, and navigation components.
- Reduce custom CSS, visual duplication, and the number of controls visible at once.
- Keep the interface accessible and responsive, with desktop and notebook as the primary target.
- Implement and verify one independently committable step at a time.

## Confirmed Product Decisions

- Dashboard remains the default page.
- Typical installations contain 1-15 mappings, created mostly during initial installation.
- Devices is primarily a status inspection page; manual control remains a secondary detail action.
- The default UI language is English. English and Czech are supported through `vue-i18n`.
- The initial locale follows the browser, can be changed manually, and is stored in `localStorage`.
- Theme, locale, UI level, and refresh interval belong in the user Preferences menu.
- Runtime state refresh is automatic, uses one global interval, defaults to 10 seconds, and offers 5/10/30/60 seconds and Off.
- Polling pauses while the browser tab is hidden and must not overwrite local form state.
- Short operation results use `v-snackbar`; persistent errors and actionable warnings use `v-alert`.
- Every editable form uses the same dirty-state guard, Save/Discard actions, and navigation/reload warning.
- P4 firmware is not built during local UI work until explicitly requested.

## Navigation

- Operations: Dashboard, Devices
- Configuration: Mappings, H2 + Zigbee, Network
- Maintenance: Firmware, Run setup again
- Diagnostics: visible only in Debug mode

Setup is prominent while setup is required. After completion, it moves to Maintenance as `Run setup again`.
Existing hash route identifiers remain compatible.

## Installation Workflow

1. Configure and test Home Assistant.
2. Verify that H2 is reachable.
3. Verify that the Zigbee stack is ready. Pairing is not attempted before mappings exist.
4. Finish Setup and open Mappings.
5. Create mappings and save them.
6. Offer `Restart H2 now / Later` when endpoints need rebuilding.
7. Open H2 + Zigbee and pair the device.
8. Offer `Go to Dashboard` after successful pairing without forcing navigation.

Setup uses an explicit Continue button and supports Back. H2 and Zigbee verification may be skipped, but the installation remains incomplete. Advanced mode provides a confirmed `Mark setup as complete` fallback for upgraded installations. This requires a backward-compatible persisted P4 configuration flag.

## Mappings Workflow

- Home Assistant entities load automatically when the page opens.
- Users select only loaded entities; manual Entity ID input is not offered.
- If HA is unavailable, existing mappings remain readable/removable, but new mappings cannot be created until Retry succeeds.
- Only one mapping editor is expanded at a time.
- Endpoint ID is assigned automatically and editable only in Advanced mode.
- Mapping name is prefilled from HA and remains editable.
- Mapping type follows the HA domain. Switch/light entities may choose outlet or light Zigbee presentation.
- Sensor kind follows HA `device_class` and is editable only in Advanced mode.
- Removal is staged until Save and immediately offers Undo.
- Leaving, refreshing, or closing with unsaved changes requires confirmation.

## Page Targets

### Dashboard

- Replace four large cards with one compact Bridge status list.
- Remove pseudo-percentage progress bars.
- Keep one prominent Next action.
- Runtime details are collapsed in Standard mode and available in Advanced/Debug.

### Devices

- Sort unavailable or attention-required devices first.
- The default row shows name, type, HA state, and availability.
- Entity ID, endpoint, and manual control appear only in expanded details.
- Do not claim an independent Zigbee state until the backend provides one.
- Add a later backend stage for last H2-reported state, timestamp, and stale/synchronization status.

### H2 + Zigbee

- Standard mode focuses on connection state and one recommended Pair/Reannounce/Restart action.
- Transport selection, UART/USB details, network scan, and technical data use Advanced disclosure.
- Disconnect is a secondary menu action and always requires confirmation.
- `Scan Networks` is available only in Advanced mode.

### Network

- DHCP is the primary path.
- Static IPv4 and custom DNS live under Advanced network settings.
- Saving a change that requires restart opens `Restart now / Later`.

### Firmware

- Use equal P4, H2, and Configuration backup tabs.
- Each firmware tab has one version/readiness summary, one file input, and one primary upload action.
- Upload confirmation shows target, file, and expected temporary unavailability/restart.
- Backup and Restore move here from Setup.

### Diagnostics

- Use Console and Raw data views.
- Remove the duplicate Network summary.
- Use a fullscreen Vuetify dialog for the expanded console.

## Implementation Sequence

1. Add `vue-i18n`, EN/CS locale infrastructure, browser detection, manual selection, and persistence.
2. Centralize Preferences and the shared automatic refresh interval.
3. Simplify the top bar and group navigation while preserving hash routes.
4. Add shared snackbar feedback and form dirty-state guards.
5. Persist setup completion in the P4 configuration through a backward-compatible API extension.
6. Convert Setup to the guided installation workflow.
7. Simplify Mappings with a compact list and single inline editor.
8. Simplify Dashboard and Devices.
9. Refocus H2 + Zigbee around connection and pairing.
10. Consolidate Firmware, H2/P4 upload confirmation, and Configuration backup.
11. Simplify Network and add the restart decision dialog.
12. Streamline Diagnostics.
13. Add actual H2-reported endpoint state as a separate backend feature.
14. Remove legacy selectors and remaining fragile Vuetify DOM overrides.

Each step receives its own commit, local web build, relevant Playwright coverage, and a manual desktop/mobile verification checkpoint before the next step starts.

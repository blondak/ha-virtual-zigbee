<script setup>
import { computed, ref, watch } from 'vue'
import { Plus, RefreshCw, Save, Trash2 } from '@lucide/vue'
import PageHeader from '../components/ui/PageHeader.vue'
import { toneColor } from '../utils/vuetifyTone'

const props = defineProps({
  config: {
    type: Object,
    default: null,
  },
  uiMode: {
    type: String,
    default: 'standard',
  },
  saving: {
    type: Boolean,
    default: false,
  },
  saveError: {
    type: String,
    default: '',
  },
  saveMessage: {
    type: String,
    default: '',
  },
  haEntities: {
    type: Object,
    default: () => ({}),
  },
  haEntitiesLoading: {
    type: Boolean,
    default: false,
  },
  haEntitiesError: {
    type: String,
    default: '',
  },
})

const emit = defineEmits({
  save: (mappings) => Array.isArray(mappings),
  refreshEntities: null,
})

const domainOptions = ['switch', 'light', 'sensor', 'binary_sensor']
const sensorKindOptions = ['generic', 'temperature', 'humidity', 'illuminance', 'battery']
const maxEntityPickerResults = 80
const rows = ref([])
const entityPickerOpenIndex = ref(-1)
const entitySearchText = ref({})

const domainDescriptors = {
  switch: {
    label: 'Switch',
    zigbee: 'Zigbee outlet',
    detail: 'Use for switch.* entities that should look like controllable outlets.',
  },
  light: {
    label: 'Light',
    zigbee: 'Zigbee on/off light',
    detail: 'Use for light.* entities. The current H2 runtime mirrors on/off only.',
  },
  sensor: {
    label: 'Sensor',
    zigbee: 'Zigbee sensor',
    detail: 'Stored in the plan; active Zigbee sensor endpoints are not enabled yet.',
  },
  binary_sensor: {
    label: 'Binary sensor',
    zigbee: 'Zigbee binary sensor',
    detail: 'Stored in the plan; active Zigbee binary sensor endpoints are not enabled yet.',
  },
}

const mappings = computed(() => props.config?.config?.mappings ?? [])
const domainCounts = computed(() => {
  return rows.value.reduce((counts, mapping) => {
    const domain = mapping.domain || 'unknown'
    counts[domain] = (counts[domain] ?? 0) + 1
    return counts
  }, {})
})

const domainItems = computed(() =>
  domainOptions.map((domain) => ({
    label: domain,
    value: domainCounts.value[domain] ?? 0,
  })),
)

const advancedMode = computed(() => props.uiMode !== 'standard')
const dirty = computed(() => JSON.stringify(normalizeRows(rows.value)) !== JSON.stringify(normalizeRows(mappings.value)))
const localValidation = computed(() => validateRows(rows.value))
const loadedEntityCount = computed(() => {
  return domainOptions.reduce((total, domain) => total + entitiesForDomain(domain).length, 0)
})
const workflowItems = computed(() => [
  {
    label: '1. Load HA entities',
    value: props.haEntitiesLoading ? 'Loading' : loadedEntityCount.value > 0 ? `${loadedEntityCount.value} loaded` : 'Manual entry',
    detail: loadedEntityCount.value > 0
      ? 'Entity picker can search loaded Home Assistant entities.'
      : 'Load entities for faster selection, or type entity IDs manually.',
    tone: loadedEntityCount.value > 0 ? 'success' : 'neutral',
  },
  {
    label: '2. Map endpoints',
    value: `${rows.value.length} ${rows.value.length === 1 ? 'endpoint' : 'endpoints'}`,
    detail: 'Domain controls how the endpoint is exposed over Zigbee.',
    tone: rows.value.length > 0 ? 'success' : 'warning',
  },
  {
    label: '3. Save and sync',
    value: dirty.value ? 'Unsaved changes' : 'Up to date',
    detail: localValidation.value || (dirty.value ? 'Save writes the plan to P4 and syncs it to H2.' : 'Stored mappings match the editor.'),
    tone: localValidation.value || dirty.value ? 'warning' : 'success',
  },
])
const saveDisabledReason = computed(() => {
  if (props.saving) {
    return 'Saving mappings'
  }
  if (localValidation.value) {
    return localValidation.value
  }
  if (!dirty.value) {
    return 'No unsaved changes'
  }
  return ''
})

watch(
  () => mappings.value,
  (nextMappings) => {
    rows.value = normalizeRows(nextMappings)
    resetEntityPickerState()
  },
  { immediate: true, deep: true },
)

function normalizeRows(source) {
  return (Array.isArray(source) ? source : []).map((mapping) => ({
    endpointId: Number(mapping.endpointId ?? mapping.endpoint_id ?? 0),
    domain: mapping.domain || domainFromEntityId(mapping.entityId ?? mapping.entity_id ?? ''),
    sensorKind: mapping.sensorKind ?? mapping.sensor_kind ?? 'generic',
    name: mapping.name ?? '',
    entityId: mapping.entityId ?? mapping.entity_id ?? '',
  }))
}

function domainFromEntityId(entityId) {
  const dot = String(entityId).indexOf('.')
  const domain = dot > 0 ? String(entityId).slice(0, dot) : 'switch'
  return domainOptions.includes(domain) ? domain : 'switch'
}

function domainLabel(domain) {
  return domainDescriptors[domain]?.label ?? domain
}

function domainZigbeeTarget(domain) {
  return domainDescriptors[domain]?.zigbee ?? 'Zigbee endpoint'
}

function domainDetail(domain) {
  return domainDescriptors[domain]?.detail ?? ''
}

function nextEndpointId() {
  const used = rows.value.map((row) => Number(row.endpointId) || 0)
  for (let id = 1; id <= 240; id += 1) {
    if (!used.includes(id)) {
      return id
    }
  }
  return 240
}

function addRow() {
  const row = {
    endpointId: nextEndpointId(),
    domain: 'switch',
    sensorKind: 'generic',
    name: '',
    entityId: defaultEntityIdForDomain('switch'),
  }
  onEntityChange(row)
  rows.value = [...rows.value, row]
}

function removeRow(index) {
  rows.value = rows.value.filter((_, rowIndex) => rowIndex !== index)
  resetEntityPickerState()
}

function resetEntityPickerState() {
  entityPickerOpenIndex.value = -1
  entitySearchText.value = {}
}

function onDomainChange(row, index) {
  const oldEntityId = row.entityId

  if (row.domain !== 'sensor') {
    row.sensorKind = 'generic'
  }

  if (!row.entityId || !row.entityId.startsWith(`${row.domain}.`)) {
    row.entityId = defaultEntityIdForDomain(row.domain)
    if (!row.name || row.name === oldEntityId) {
      row.name = ''
    }
    onEntityChange(row)
  }
  entitySearchText.value = {
    ...entitySearchText.value,
    [index]: row.entityId,
  }
}

function entitiesForDomain(domain) {
  const entities = props.haEntities?.[domain]
  return Array.isArray(entities) ? entities : []
}

function defaultEntityIdForDomain(domain) {
  return entitiesForDomain(domain)[0]?.entityId || `${domain}.`
}

function entityOptionsForRow(row) {
  const entities = entitiesForDomain(row.domain)
  if (entities.length === 0) {
    return []
  }

  if (!row.entityId || entities.some((entity) => entity.entityId === row.entityId)) {
    return entities
  }

  return [
    {
      entityId: row.entityId,
      name: row.entityId,
      domain: row.domain,
      sensorKind: row.sensorKind,
      state: '',
    },
    ...entities,
  ]
}

function entityOptionLabel(entity) {
  const name = entity.name && entity.name !== entity.entityId ? `${entity.name} (${entity.entityId})` : entity.entityId
  return entity.state ? `${name} - ${entity.state}` : name
}

function entityOptionMeta(entity) {
  const parts = [entity.entityId]
  if (entity.state) {
    parts.push(entity.state)
  }
  if (entity.deviceClass) {
    parts.push(entity.deviceClass)
  }
  return parts.join(' - ')
}

function normalizedEntitySearch(value) {
  return String(value ?? '').trim().toLowerCase()
}

function entitySearchValue(index, row) {
  return Object.prototype.hasOwnProperty.call(entitySearchText.value, index)
    ? entitySearchText.value[index]
    : row.entityId
}

function entityMatchesSearch(entity, query) {
  if (!query) {
    return true
  }
  return [
    entity.entityId,
    entity.name,
    entity.state,
    entity.deviceClass,
    entity.unit,
    entity.sensorKind,
  ]
    .filter(Boolean)
    .some((value) => String(value).toLowerCase().includes(query))
}

function filteredEntityOptionsForRow(row, index) {
  const query = normalizedEntitySearch(entitySearchValue(index, row))
  return entityOptionsForRow(row).filter((entity) => entityMatchesSearch(entity, query))
}

function visibleEntityOptionsForRow(row, index) {
  return filteredEntityOptionsForRow(row, index).slice(0, maxEntityPickerResults)
}

function hiddenEntityResultCount(row, index) {
  return Math.max(0, filteredEntityOptionsForRow(row, index).length - maxEntityPickerResults)
}

function openEntityPicker(index) {
  entityPickerOpenIndex.value = index
  entitySearchText.value = {
    ...entitySearchText.value,
    [index]: '',
  }
}

function entityPickerInputId(index) {
  return `mapping-entity-${index}`
}

function entityPickerListId(index) {
  return `mapping-entity-list-${index}`
}

function closeEntityPicker(index) {
  if (entityPickerOpenIndex.value === index) {
    entityPickerOpenIndex.value = -1
  }
}

function onEntitySearchInput(index, event) {
  entitySearchText.value = {
    ...entitySearchText.value,
    [index]: event.target.value,
  }
}

function commitEntitySearch(row, index) {
  const query = String(entitySearchText.value[index] ?? '').trim()
  if (query && query !== row.entityId) {
    row.entityId = query
    onEntityChange(row)
  }
  const next = { ...entitySearchText.value }
  delete next[index]
  entitySearchText.value = next
  closeEntityPicker(index)
}

function cancelEntitySearch(index) {
  const next = { ...entitySearchText.value }
  delete next[index]
  entitySearchText.value = next
  closeEntityPicker(index)
}

function selectEntity(row, index, entity) {
  row.entityId = entity.entityId
  const next = { ...entitySearchText.value }
  delete next[index]
  entitySearchText.value = next
  closeEntityPicker(index)
  onEntityChange(row)
}

function onEntityChange(row) {
  const entity = entitiesForDomain(row.domain).find((candidate) => candidate.entityId === row.entityId)
  if (!entity) {
    return
  }

  if (!row.name || row.name === row.entityId) {
    row.name = entity.name || entity.entityId
  }
  if (row.domain === 'sensor') {
    row.sensorKind = entity.sensorKind || 'generic'
  }
}

function validateRows(candidateRows) {
  const endpoints = new Set()
  const entityIds = new Set()

  for (const row of candidateRows) {
    const endpointId = Number(row.endpointId)
    if (!Number.isInteger(endpointId) || endpointId < 1 || endpointId > 240) {
      return 'Endpoint ID must be in range 1..240.'
    }
    if (endpoints.has(endpointId)) {
      return 'Endpoint IDs must be unique.'
    }
    endpoints.add(endpointId)

    if (!domainOptions.includes(row.domain)) {
      return 'Domain is unsupported.'
    }
    if (!row.name || row.name.length > 32) {
      return 'Name must be 1..32 characters.'
    }
    if (!row.entityId || row.entityId.length > 96) {
      return 'Entity ID must be 1..96 characters.'
    }
    if (!row.entityId.startsWith(`${row.domain}.`)) {
      return 'Entity ID domain must match the selected domain.'
    }
    if (entityIds.has(row.entityId)) {
      return 'Entity IDs must be unique.'
    }
    entityIds.add(row.entityId)
    if (row.domain !== 'sensor' && row.sensorKind !== 'generic') {
      return 'Sensor kind is only valid for sensor mappings.'
    }
  }

  return ''
}

function saveRows() {
  const validation = localValidation.value
  if (validation) {
    return
  }

  emit('save', normalizeRows(rows.value).map((row) => ({
    ...row,
    endpointId: Number(row.endpointId),
    sensorKind: row.domain === 'sensor' ? row.sensorKind : 'generic',
  })))
}
</script>

<template>
  <div class="page-stack">
    <PageHeader title="Mappings" subtitle="Home Assistant entities mirrored as Zigbee endpoints">
      <template #actions>
        <v-btn variant="outlined" :loading="haEntitiesLoading" :disabled="haEntitiesLoading" @click="$emit('refreshEntities')">
          <template #prepend>
            <RefreshCw :size="17" :class="{ 'is-spinning': haEntitiesLoading }" />
          </template>
          Load Entities
        </v-btn>
      </template>
    </PageHeader>

    <v-row dense tag="section" aria-label="Mapping workflow">
      <v-col v-for="item in workflowItems" :key="item.label" cols="12" md="4">
        <v-card tag="article" class="workflow-step-card" variant="flat">
          <v-chip size="small" :color="toneColor(item.tone)">{{ item.tone === 'success' ? 'ready' : item.tone }}</v-chip>
          <span>{{ item.label }}</span>
          <strong>{{ item.value }}</strong>
          <p>{{ item.detail }}</p>
        </v-card>
      </v-col>
    </v-row>

    <v-row dense tag="section" aria-label="Mapping summary">
      <v-col v-for="item in domainItems" :key="item.label" cols="12" sm="6" lg="3">
        <v-card tag="article" class="summary-tile" variant="flat">
          <span>{{ domainLabel(item.label) }}</span>
          <strong>{{ item.value }}</strong>
          <small>{{ domainZigbeeTarget(item.label) }}</small>
          <v-chip size="small" :color="toneColor(item.value > 0 ? 'success' : 'neutral')">
            {{ item.value > 0 ? 'mapped' : 'empty' }}
          </v-chip>
        </v-card>
      </v-col>
    </v-row>

    <v-card class="panel-card" variant="flat">
      <v-card-item>
        <v-card-title>Endpoint Plan</v-card-title>
        <v-card-subtitle>Select the HA domain first; it controls the Zigbee device type.</v-card-subtitle>
        <template #append>
        <div class="button-row">
        <v-btn variant="outlined" @click="addRow">
          <template #prepend>
            <Plus :size="17" />
          </template>
          Add Mapping
        </v-btn>
        <v-btn
          color="primary"
          variant="flat"
          :disabled="saving || !dirty || Boolean(localValidation)"
          :loading="saving"
          :title="saveDisabledReason || undefined"
          @click="saveRows"
        >
          <template #prepend>
            <Save :size="17" />
          </template>
          Save Changes
        </v-btn>
        </div>
        </template>
      </v-card-item>
      <v-card-text>

      <v-alert
        v-if="rows.length === 0"
        type="info"
       
        title="No mappings"
        text="Load Home Assistant entities for faster selection, then add the entities that should appear as Zigbee endpoints."
      />

      <div v-else class="mapping-editor">
        <article v-for="(row, index) in rows" :key="`${index}-${row.entityId}`" class="mapping-editor-row">
          <header class="mapping-editor-row__summary">
            <div>
              <v-chip size="small" color="secondary">{{ domainLabel(row.domain) }}</v-chip>
              <strong>{{ row.name || row.entityId || `Endpoint ${row.endpointId}` }}</strong>
              <p>{{ domainZigbeeTarget(row.domain) }} / {{ row.entityId || 'No entity selected' }}</p>
            </div>
            <v-btn variant="text" icon :disabled="saving" aria-label="Remove mapping" @click="removeRow(index)">
              <Trash2 :size="18" />
            </v-btn>
          </header>

          <v-text-field v-model.number="row.endpointId" label="Endpoint" type="number" min="1" max="240" :disabled="saving" hint="Stable Zigbee endpoint ID." persistent-hint />

          <v-select v-model="row.domain" label="Domain" :items="domainOptions" :item-title="domainLabel" :disabled="saving" :hint="domainZigbeeTarget(row.domain)" persistent-hint @update:model-value="onDomainChange(row, index)" />

          <v-select v-model="row.sensorKind" label="Sensor kind" :items="sensorKindOptions" :disabled="saving || row.domain !== 'sensor'" :hint="row.domain === 'sensor' ? 'Controls the future Zigbee sensor type.' : 'Only used by sensor mappings.'" persistent-hint />

          <v-text-field v-model.trim="row.name" label="Name" maxlength="32" :disabled="saving" hint="Displayed name, max 32 characters." persistent-hint />

          <div class="form-field mapping-editor-row__entity">
            <span>Entity ID</span>
            <div
              v-if="entityOptionsForRow(row).length > 0"
              class="entity-picker"
              :class="{ 'is-open': entityPickerOpenIndex === index }"
              role="combobox"
              :aria-expanded="entityPickerOpenIndex === index ? 'true' : 'false'"
              aria-haspopup="listbox"
              :aria-controls="entityPickerListId(index)"
            >
              <input
                :id="entityPickerInputId(index)"
                type="text"
                :value="entitySearchValue(index, row)"
                maxlength="96"
                autocomplete="off"
                :disabled="saving"
                placeholder="Filter entity"
                @focus="openEntityPicker(index)"
                @input="onEntitySearchInput(index, $event)"
                @keydown.enter.prevent="commitEntitySearch(row, index)"
                @keydown.esc.prevent="cancelEntitySearch(index)"
                @blur="commitEntitySearch(row, index)"
              />
              <div v-if="entityPickerOpenIndex === index" :id="entityPickerListId(index)" class="entity-picker__menu" role="listbox">
                <button
                  v-for="entity in visibleEntityOptionsForRow(row, index)"
                  :key="entity.entityId"
                  type="button"
                  class="entity-picker__option"
                  :class="{ 'is-selected': entity.entityId === row.entityId }"
                  role="option"
                  :aria-selected="entity.entityId === row.entityId ? 'true' : 'false'"
                  @mousedown.prevent="selectEntity(row, index, entity)"
                >
                  <strong>{{ entity.name || entity.entityId }}</strong>
                  <span>{{ entityOptionMeta(entity) }}</span>
                </button>
                <div v-if="filteredEntityOptionsForRow(row, index).length === 0" class="entity-picker__empty">
                  No matching entities
                </div>
                <div v-else-if="hiddenEntityResultCount(row, index) > 0" class="entity-picker__empty">
                  {{ hiddenEntityResultCount(row, index) }} more results hidden
                </div>
              </div>
            </div>
            <input v-else v-model.trim="row.entityId" type="text" maxlength="96" :disabled="saving" />
            <small class="field-hint">{{ domainDetail(row.domain) }}</small>
          </div>
        </article>
      </div>

      <v-alert v-if="localValidation" :text="localValidation" type="warning" />
      <v-alert v-if="saveMessage" :text="saveMessage" type="success" role="status" />
      <v-alert v-if="saveError" title="Mappings save failed" :text="saveError" type="error" role="alert" />
      <v-alert v-if="haEntitiesError" title="Home Assistant entities failed" :text="haEntitiesError" type="error" role="alert" />
      </v-card-text>
    </v-card>

    <v-card v-if="advancedMode" class="panel-card" variant="flat">
      <v-card-item>
        <v-card-title>Validation</v-card-title>
      </v-card-item>
      <v-card-text>
      <div class="detail-grid">
        <div>
          <span>Stored mappings</span>
          <strong>{{ mappings.length }}</strong>
        </div>
        <div>
          <span>Edited mappings</span>
          <strong>{{ rows.length }}</strong>
        </div>
        <div>
          <span>Loaded HA entities</span>
          <strong>{{ loadedEntityCount }}</strong>
        </div>
        <div>
          <span>Endpoint changes</span>
          <strong>restart H2</strong>
        </div>
      </div>
      </v-card-text>
    </v-card>
  </div>
</template>

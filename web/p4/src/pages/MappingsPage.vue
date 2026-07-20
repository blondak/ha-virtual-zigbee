<script setup>
import { computed, onMounted, ref, watch } from 'vue'
import { Plus, RefreshCw, Save, Trash2, Undo2 } from '@lucide/vue'
import PageHeader from '../components/ui/PageHeader.vue'
import { useUnsavedChanges } from '../composables/useUnsavedChanges'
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
const entityFilterKeys = ['title', 'value', 'raw.name', 'raw.entityId', 'raw.state', 'raw.deviceClass', 'raw.sensorKind']
const rows = ref([])
const autoEntityLoadRequested = ref(false)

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
const { discardChanges } = useUnsavedChanges({
  id: 'mappings',
  label: 'Mappings',
  isDirty: dirty,
  onDiscard: resetRows,
})
const localValidation = computed(() => validateRows(rows.value))
const loadedEntityCount = computed(() => {
  return domainOptions.reduce((total, domain) => total + entitiesForDomain(domain).length, 0)
})
const workflowItems = computed(() => [
  {
    label: '1. HA entities',
    value: props.haEntitiesLoading ? 'Loading' : loadedEntityCount.value > 0 ? `${loadedEntityCount.value} loaded` : 'Manual fallback',
    detail: loadedEntityCount.value > 0
      ? 'Entity picker can search loaded Home Assistant entities.'
      : props.haEntitiesLoading
        ? 'Loading entity list from Home Assistant for searchable selection.'
        : 'Entity loading is unavailable; type entity IDs manually or retry loading.',
    tone: loadedEntityCount.value > 0 ? 'success' : props.haEntitiesLoading ? 'warning' : 'neutral',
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
  resetRows,
  { immediate: true, deep: true },
)

onMounted(() => {
  requestEntitiesForMapping()
})

function normalizeRows(source) {
  return (Array.isArray(source) ? source : []).map((mapping) => ({
    endpointId: Number(mapping.endpointId ?? mapping.endpoint_id ?? 0),
    domain: mapping.domain || domainFromEntityId(mapping.entityId ?? mapping.entity_id ?? ''),
    sensorKind: mapping.sensorKind ?? mapping.sensor_kind ?? 'generic',
    name: mapping.name ?? '',
    entityId: mapping.entityId ?? mapping.entity_id ?? '',
  }))
}

function resetRows(source = mappings.value) {
  rows.value = normalizeRows(source)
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
}

function onDomainChange(row) {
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
}

function entitiesForDomain(domain) {
  const entities = props.haEntities?.[domain]
  return Array.isArray(entities) ? entities : []
}

function requestEntitiesForMapping() {
  if (autoEntityLoadRequested.value || props.haEntitiesLoading || loadedEntityCount.value > 0) {
    return
  }

  autoEntityLoadRequested.value = true
  emit('refreshEntities')
}

function defaultEntityIdForDomain(domain) {
  return entitiesForDomain(domain)[0]?.entityId || `${domain}.`
}

function entityOptionsForRow(row) {
  const entities = entitiesForDomain(row.domain)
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

function hasLoadedEntitiesForRow(row) {
  return entitiesForDomain(row.domain).length > 0
}

function entityFieldHint(row) {
  const detail = domainDetail(row.domain)
  if (props.haEntitiesLoading) {
    return `${detail} Loading Home Assistant entities...`
  }
  if (!hasLoadedEntitiesForRow(row)) {
    return `${detail} Type an entity ID manually, or retry loading HA entities.`
  }
  return detail
}

function entityOptionSource(option) {
  return option?.raw ?? option
}

function entityOptionTitle(option) {
  const entity = entityOptionSource(option)
  if (!entity) {
    return option?.title ?? ''
  }
  if (typeof entity === 'string') {
    return entity
  }
  return entity.entityId || entity.value || entity.title || ''
}

function entityOptionDisplayTitle(option) {
  const entity = entityOptionSource(option)
  if (!entity) {
    return option?.title ?? ''
  }
  if (typeof entity === 'string') {
    return entity
  }
  return entity.name || entity.entityId || entity.title || option?.title || ''
}

function entityOptionMeta(option) {
  const entity = entityOptionSource(option)
  if (!entity) {
    return ''
  }
  if (typeof entity === 'string') {
    return entity
  }
  const parts = [entity.entityId || entity.value || entity.title]
  if (entity.state) {
    parts.push(entity.state)
  }
  if (entity.deviceClass) {
    parts.push(entity.deviceClass)
  }
  return parts.join(' - ')
}

function entityIdFromAutocompleteValue(value) {
  if (typeof value === 'string') {
    return value
  }
  if (typeof value?.entityId === 'string') {
    return value.entityId
  }
  if (typeof value?.value === 'string') {
    return value.value
  }
  if (value?.raw) {
    return entityIdFromAutocompleteValue(value.raw)
  }
  if (typeof value?.title === 'string') {
    return value.title
  }
  return ''
}

function onEntityAutocompleteChange(row, value) {
  row.entityId = entityIdFromAutocompleteValue(value).trim()
  row.entitySearchText = row.entityId
  onEntityChange(row)
}

function onEntitySearch(row, value) {
  row.entitySearchText = value ?? ''
}

function commitEntitySearch(row) {
  const entityId = String(row.entitySearchText ?? '').trim()
  if (!entityId || entityId === row.entityId) {
    return
  }

  row.entityId = entityId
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
        <v-card tag="article" class="workflow-step-card">
          <v-chip size="small" :color="toneColor(item.tone)">{{ item.tone === 'success' ? 'ready' : item.tone }}</v-chip>
          <span>{{ item.label }}</span>
          <strong>{{ item.value }}</strong>
          <p>{{ item.detail }}</p>
        </v-card>
      </v-col>
    </v-row>

    <v-row dense tag="section" aria-label="Mapping summary">
      <v-col v-for="item in domainItems" :key="item.label" cols="12" sm="6" lg="3">
        <v-card tag="article" class="summary-tile">
          <span>{{ domainLabel(item.label) }}</span>
          <strong>{{ item.value }}</strong>
          <small>{{ domainZigbeeTarget(item.label) }}</small>
          <v-chip size="small" :color="toneColor(item.value > 0 ? 'success' : 'neutral')">
            {{ item.value > 0 ? 'mapped' : 'empty' }}
          </v-chip>
        </v-card>
      </v-col>
    </v-row>

    <v-card class="panel-card">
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
        <v-btn variant="text" :disabled="saving || !dirty" @click="discardChanges">
          <template #prepend>
            <Undo2 :size="17" />
          </template>
          Discard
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
        <article v-for="(row, index) in rows" :key="`${index}-${row.endpointId}`" class="mapping-editor-row">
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

          <v-select v-model="row.domain" label="Domain" :items="domainOptions" :item-title="domainLabel" :disabled="saving" :hint="domainZigbeeTarget(row.domain)" persistent-hint @update:model-value="onDomainChange(row)" />

          <v-select v-model="row.sensorKind" label="Sensor kind" :items="sensorKindOptions" :disabled="saving || row.domain !== 'sensor'" :hint="row.domain === 'sensor' ? 'Controls the future Zigbee sensor type.' : 'Only used by sensor mappings.'" persistent-hint />

          <v-text-field v-model.trim="row.name" label="Name" maxlength="32" :disabled="saving" hint="Displayed name, max 32 characters." persistent-hint />

          <v-autocomplete
            class="mapping-editor-row__entity"
            :model-value="row.entityId"
            label="Entity ID"
            :items="entityOptionsForRow(row)"
            :item-title="entityOptionTitle"
            item-value="entityId"
            :filter-keys="entityFilterKeys"
            maxlength="96"
            autocomplete="off"
            :disabled="saving || haEntitiesLoading"
            :loading="haEntitiesLoading"
            placeholder="Search entity"
            :hint="entityFieldHint(row)"
            persistent-hint
            clearable
            no-data-text="No matching entities"
            @update:model-value="onEntityAutocompleteChange(row, $event)"
            @update:search="onEntitySearch(row, $event)"
            @update:focused="!$event && commitEntitySearch(row)"
            @keydown.enter.prevent="commitEntitySearch(row)"
          >
            <template #item="{ props: itemProps, item }">
              <v-list-item v-bind="itemProps" :title="entityOptionDisplayTitle(item)" :subtitle="entityOptionMeta(item)" />
            </template>
          </v-autocomplete>
        </article>
      </div>

      <v-alert v-if="localValidation" :text="localValidation" type="warning" />
      <v-alert v-if="saveError" title="Mappings save failed" :text="saveError" type="error" role="alert" />
      <v-alert v-if="haEntitiesError" title="Home Assistant entities failed" :text="haEntitiesError" type="error" role="alert" />
      </v-card-text>
    </v-card>

    <v-card v-if="advancedMode" class="panel-card">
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

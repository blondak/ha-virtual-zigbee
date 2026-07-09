<script setup>
import { computed, ref, watch } from 'vue'
import { Plus, RefreshCw, Save, Trash2 } from '@lucide/vue'
import BaseButton from '../components/ui/BaseButton.vue'
import BaseCard from '../components/ui/BaseCard.vue'
import EmptyState from '../components/ui/EmptyState.vue'
import ErrorState from '../components/ui/ErrorState.vue'
import PageHeader from '../components/ui/PageHeader.vue'
import StatusBadge from '../components/ui/StatusBadge.vue'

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

const mappings = computed(() => props.config?.config?.mappings ?? [])
const domainCounts = computed(() => {
  return mappings.value.reduce((counts, mapping) => {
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
        <BaseButton variant="secondary" :loading="haEntitiesLoading" :disabled="haEntitiesLoading" @click="$emit('refreshEntities')">
          <template #icon>
            <RefreshCw :size="17" :class="{ 'is-spinning': haEntitiesLoading }" />
          </template>
          Load Entities
        </BaseButton>
        <BaseButton variant="secondary" @click="addRow">
          <template #icon>
            <Plus :size="17" />
          </template>
          Add
        </BaseButton>
        <BaseButton variant="primary" :disabled="saving || !dirty || Boolean(localValidation)" :loading="saving" @click="saveRows">
          <template #icon>
            <Save :size="17" />
          </template>
          Save
        </BaseButton>
      </template>
    </PageHeader>

    <section class="summary-grid" aria-label="Mapping summary">
      <article v-for="item in domainItems" :key="item.label" class="summary-tile">
        <span>{{ item.label }}</span>
        <strong>{{ item.value }}</strong>
        <StatusBadge :label="item.value > 0 ? 'mapped' : 'empty'" :tone="item.value > 0 ? 'success' : 'neutral'" />
      </article>
    </section>

    <BaseCard title="Endpoint Plan">
      <EmptyState
        v-if="rows.length === 0"
        title="No mappings"
        message="Add Home Assistant entities that should appear as Zigbee endpoints."
      />

      <div v-else class="mapping-editor">
        <article v-for="(row, index) in rows" :key="`${index}-${row.entityId}`" class="mapping-editor-row">
          <label class="form-field">
            <span>Endpoint</span>
            <input v-model.number="row.endpointId" type="number" min="1" max="240" :disabled="saving" />
          </label>

          <label class="form-field">
            <span>Domain</span>
            <select v-model="row.domain" :disabled="saving" @change="onDomainChange(row, index)">
              <option v-for="domain in domainOptions" :key="domain" :value="domain">{{ domain }}</option>
            </select>
          </label>

          <label class="form-field">
            <span>Sensor kind</span>
            <select v-model="row.sensorKind" :disabled="saving || row.domain !== 'sensor'">
              <option v-for="kind in sensorKindOptions" :key="kind" :value="kind">{{ kind }}</option>
            </select>
          </label>

          <label class="form-field">
            <span>Name</span>
            <input v-model.trim="row.name" type="text" maxlength="32" :disabled="saving" />
          </label>

          <div class="form-field mapping-editor-row__entity">
            <span>Entity ID</span>
            <div
              v-if="entityOptionsForRow(row).length > 0"
              class="entity-picker"
              :class="{ 'is-open': entityPickerOpenIndex === index }"
            >
              <input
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
              <div v-if="entityPickerOpenIndex === index" class="entity-picker__menu">
                <button
                  v-for="entity in visibleEntityOptionsForRow(row, index)"
                  :key="entity.entityId"
                  type="button"
                  class="entity-picker__option"
                  :class="{ 'is-selected': entity.entityId === row.entityId }"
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
          </div>

          <BaseButton variant="ghost" size="icon" :disabled="saving" aria-label="Remove mapping" @click="removeRow(index)">
            <template #icon>
              <Trash2 :size="18" />
            </template>
          </BaseButton>
        </article>
      </div>

      <p v-if="localValidation" class="notice notice--warning">{{ localValidation }}</p>
      <p v-if="saveMessage" class="notice notice--success" role="status">{{ saveMessage }}</p>
      <ErrorState v-if="saveError" title="Mappings save failed" :message="saveError" />
      <ErrorState v-if="haEntitiesError" title="Home Assistant entities failed" :message="haEntitiesError" />
    </BaseCard>

    <BaseCard v-if="advancedMode" title="Validation">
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
    </BaseCard>
  </div>
</template>

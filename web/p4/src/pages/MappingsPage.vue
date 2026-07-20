<script setup>
import { computed, onMounted, ref, watch } from 'vue'
import { useI18n } from 'vue-i18n'
import { Plus, RefreshCw, Save, Trash2, Undo2 } from '@lucide/vue'
import PageHeader from '../components/ui/PageHeader.vue'
import { useUnsavedChanges } from '../composables/useUnsavedChanges'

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

const { t } = useI18n({ useScope: 'global' })
const domainOptions = ['switch', 'light', 'sensor', 'binary_sensor']
const sensorKindOptions = ['generic', 'temperature', 'humidity', 'illuminance', 'battery']
const entityFilterKeys = ['title', 'value', 'raw.name', 'raw.entityId', 'raw.state', 'raw.deviceClass', 'raw.sensorKind']
const rows = ref([])
const expandedRowId = ref(null)
const autoEntityLoadRequested = ref(false)
const removalSnackbarOpen = ref(false)
const lastRemoval = ref(null)
let nextEditorRowId = 1

const mappings = computed(() => props.config?.config?.mappings ?? [])
const advancedMode = computed(() => props.uiMode !== 'standard')
const dirty = computed(() => JSON.stringify(normalizeRows(rows.value)) !== JSON.stringify(normalizeRows(mappings.value)))
const loadedEntities = computed(() => {
  const seen = new Set()
  const entities = []

  for (const domain of domainOptions) {
    for (const entity of entitiesForDomain(domain)) {
      const entityId = String(entity?.entityId ?? '')
      if (!entityId || seen.has(entityId)) {
        continue
      }
      seen.add(entityId)
      entities.push({
        ...entity,
        entityId,
        domain: domainOptions.includes(entity?.domain) ? entity.domain : domain,
      })
    }
  }

  return entities
})
const loadedEntityCount = computed(() => loadedEntities.value.length)
const availableEntityCount = computed(() => {
  const selected = new Set(rows.value.map((row) => row.entityId).filter(Boolean))
  return loadedEntities.value.filter((entity) => !selected.has(entity.entityId)).length
})
const canAddMapping = computed(() => !props.haEntitiesLoading && !props.haEntitiesError && availableEntityCount.value > 0)
const localValidation = computed(() => validateRows(rows.value))
const saveDisabledReason = computed(() => {
  if (props.saving) {
    return t('mappings.status.saving')
  }
  if (localValidation.value) {
    return localValidation.value
  }
  if (!dirty.value) {
    return t('mappings.status.noChanges')
  }
  return ''
})
const { discardChanges } = useUnsavedChanges({
  id: 'mappings',
  label: 'Mappings',
  isDirty: dirty,
  onDiscard: resetRows,
})

watch(
  () => mappings.value,
  resetRows,
  { immediate: true, deep: true },
)

onMounted(requestEntitiesForMapping)

function normalizeRows(source) {
  return (Array.isArray(source) ? source : []).map((mapping) => ({
    endpointId: Number(mapping.endpointId ?? mapping.endpoint_id ?? 0),
    domain: mapping.domain || domainFromEntityId(mapping.entityId ?? mapping.entity_id ?? ''),
    sensorKind: mapping.sensorKind ?? mapping.sensor_kind ?? 'generic',
    name: mapping.name ?? '',
    entityId: mapping.entityId ?? mapping.entity_id ?? '',
  }))
}

function createEditorRow(mapping, persisted = true) {
  const normalized = normalizeRows([mapping])[0]
  return {
    ...normalized,
    editorId: `mapping-${nextEditorRowId++}`,
    persistedEntityId: persisted ? normalized.entityId : '',
  }
}

function resetRows(source = mappings.value) {
  const nextRows = Array.isArray(source) ? source : mappings.value
  rows.value = normalizeRows(nextRows).map((mapping) => createEditorRow(mapping))
  expandedRowId.value = null
  clearRemoval()
}

function domainFromEntityId(entityId) {
  const dot = String(entityId).indexOf('.')
  const domain = dot > 0 ? String(entityId).slice(0, dot) : 'switch'
  return domainOptions.includes(domain) ? domain : 'switch'
}

function domainLabel(domain) {
  return t(`mappings.domains.${domain}`, domain)
}

function domainZigbeeTarget(domain) {
  return t(`mappings.presentations.${domain}`, t('mappings.presentations.endpoint'))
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
  if (!canAddMapping.value) {
    return
  }

  const row = createEditorRow({
    endpointId: nextEndpointId(),
    domain: 'switch',
    sensorKind: 'generic',
    name: '',
    entityId: '',
  }, false)
  rows.value = [...rows.value, row]
  expandedRowId.value = row.editorId
}

function removeRow(index) {
  const row = rows.value[index]
  if (!row) {
    return
  }

  lastRemoval.value = { row, index }
  rows.value = rows.value.filter((_, rowIndex) => rowIndex !== index)
  if (expandedRowId.value === row.editorId) {
    expandedRowId.value = null
  }
  removalSnackbarOpen.value = true
}

function undoRemoval() {
  if (!lastRemoval.value) {
    return
  }

  const { row, index } = lastRemoval.value
  const nextRows = [...rows.value]
  nextRows.splice(Math.min(index, nextRows.length), 0, row)
  rows.value = nextRows
  expandedRowId.value = row.editorId
  clearRemoval()
}

function clearRemoval() {
  lastRemoval.value = null
  removalSnackbarOpen.value = false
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

function refreshEntities() {
  emit('refreshEntities')
}

function findLoadedEntity(entityId) {
  return loadedEntities.value.find((entity) => entity.entityId === entityId)
}

function entityOptionsForRow(row) {
  const selectedByOtherRows = new Set(
    rows.value
      .filter((candidate) => candidate.editorId !== row.editorId)
      .map((candidate) => candidate.entityId)
      .filter(Boolean),
  )
  const options = loadedEntities.value.filter((entity) => !selectedByOtherRows.has(entity.entityId))

  if (!row.entityId || options.some((entity) => entity.entityId === row.entityId)) {
    return options
  }

  return [
    {
      entityId: row.entityId,
      name: row.name || row.entityId,
      domain: row.domain,
      sensorKind: row.sensorKind,
      unavailable: true,
    },
    ...options,
  ]
}

function entityOptionSource(option) {
  return option?.raw ?? option
}

function entityOptionTitle(option) {
  const entity = entityOptionSource(option)
  if (!entity) {
    return ''
  }
  if (typeof entity === 'string') {
    return entity
  }
  const entityId = entity.entityId || entity.value || entity.title || ''
  return entity.name && entity.name !== entityId ? `${entity.name} (${entityId})` : entityId
}

function entityOptionDisplayTitle(option) {
  const entity = entityOptionSource(option)
  if (!entity) {
    return ''
  }
  if (typeof entity === 'string') {
    return entity
  }
  return entity.name || entity.entityId || entity.title || ''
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
  if (entity.unavailable) {
    parts.push(t('mappings.status.notLoaded'))
  }
  return parts.filter(Boolean).join(' - ')
}

function entityItemProps(option) {
  return option?.unavailable ? { disabled: true } : {}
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
  return ''
}

function onEntityAutocompleteChange(row, value) {
  const entityId = entityIdFromAutocompleteValue(value)
  if (!entityId) {
    row.entityId = ''
    return
  }

  const entity = findLoadedEntity(entityId)
  if (!entity) {
    return
  }

  const previousEntity = findLoadedEntity(row.entityId)
  const nameWasAutomatic = !row.name || row.name === row.entityId || row.name === previousEntity?.name
  row.entityId = entity.entityId
  row.domain = entity.domain || domainFromEntityId(entity.entityId)
  row.sensorKind = row.domain === 'sensor' ? entity.sensorKind || 'generic' : 'generic'
  if (nameWasAutomatic) {
    row.name = entity.name || entity.entityId
  }
}

function mappingEntityUnavailable(row) {
  return Boolean(
    autoEntityLoadRequested.value
    && !props.haEntitiesLoading
    && row.entityId
    && !findLoadedEntity(row.entityId),
  )
}

function validateRows(candidateRows) {
  const endpoints = new Set()
  const entityIds = new Set()

  for (const row of candidateRows) {
    const endpointId = Number(row.endpointId)
    if (!Number.isInteger(endpointId) || endpointId < 1 || endpointId > 240) {
      return t('mappings.validation.endpointRange')
    }
    if (endpoints.has(endpointId)) {
      return t('mappings.validation.endpointUnique')
    }
    endpoints.add(endpointId)

    if (!domainOptions.includes(row.domain)) {
      return t('mappings.validation.domainUnsupported')
    }
    if (!row.name || row.name.length > 32) {
      return t('mappings.validation.nameLength')
    }
    if (!row.entityId || row.entityId.length > 96) {
      return t('mappings.validation.entityLength')
    }
    if (!row.entityId.startsWith(`${row.domain}.`)) {
      return t('mappings.validation.entityDomain')
    }
    if (!findLoadedEntity(row.entityId) && row.entityId !== row.persistedEntityId) {
      return t('mappings.validation.entityUnavailable')
    }
    if (entityIds.has(row.entityId)) {
      return t('mappings.validation.entityUnique')
    }
    entityIds.add(row.entityId)
    if (row.domain !== 'sensor' && row.sensorKind !== 'generic') {
      return t('mappings.validation.sensorKind')
    }
  }

  return ''
}

function saveRows() {
  if (localValidation.value) {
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
  <div class="d-flex flex-column ga-6">
    <PageHeader :title="t('mappings.title')" :subtitle="t('mappings.subtitle')">
      <template #actions>
        <v-btn variant="outlined" :loading="haEntitiesLoading" :disabled="haEntitiesLoading" @click="refreshEntities">
          <template #prepend>
            <RefreshCw :size="17" :class="{ 'is-spinning': haEntitiesLoading }" />
          </template>
          {{ t('mappings.actions.refreshEntities') }}
        </v-btn>
      </template>
    </PageHeader>

    <v-progress-linear v-if="haEntitiesLoading" indeterminate color="primary" :aria-label="t('mappings.status.loadingEntities')" />

    <v-alert
      v-if="haEntitiesError"
      type="error"
      variant="tonal"
      :title="t('mappings.errors.entitiesTitle')"
      :text="haEntitiesError"
      role="alert"
    >
      <template #append>
        <v-btn variant="text" :disabled="haEntitiesLoading" @click="refreshEntities">
          {{ t('mappings.actions.retry') }}
        </v-btn>
      </template>
    </v-alert>

    <v-card>
      <v-card-item>
        <v-card-title>{{ t('mappings.plan.title') }}</v-card-title>
        <v-card-subtitle>
          {{ t('mappings.plan.subtitle', { loaded: loadedEntityCount }) }}
        </v-card-subtitle>
        <template #append>
          <v-btn variant="outlined" :disabled="!canAddMapping || saving" @click="addRow">
            <template #prepend>
              <Plus :size="17" />
            </template>
            {{ t('mappings.actions.add') }}
          </v-btn>
        </template>
      </v-card-item>

      <v-card-text class="pt-0">
        <v-empty-state
          v-if="rows.length === 0"
          :title="t('mappings.empty.title')"
          :text="haEntitiesError ? t('mappings.empty.entitiesUnavailable') : t('mappings.empty.text')"
        >
          <template #actions>
            <v-btn v-if="canAddMapping" color="primary" variant="flat" @click="addRow">
              <template #prepend>
                <Plus :size="17" />
              </template>
              {{ t('mappings.actions.add') }}
            </v-btn>
            <v-btn v-else-if="!haEntitiesLoading" variant="outlined" @click="refreshEntities">
              <template #prepend>
                <RefreshCw :size="17" />
              </template>
              {{ t('mappings.actions.retry') }}
            </v-btn>
          </template>
        </v-empty-state>

        <v-expansion-panels v-else v-model="expandedRowId" variant="accordion">
          <v-expansion-panel v-for="(row, index) in rows" :key="row.editorId" :value="row.editorId">
            <v-expansion-panel-title>
              <v-list-item
                class="pa-0 flex-grow-1"
                :title="row.name || row.entityId || t('mappings.mapping.new')"
                :subtitle="row.entityId || t('mappings.mapping.selectEntity')"
              >
                <template #prepend>
                  <v-chip class="mr-3" size="small" variant="tonal">
                    {{ t('mappings.mapping.endpointShort', { id: row.endpointId }) }}
                  </v-chip>
                </template>
                <template #append>
                  <v-chip size="small" color="secondary" variant="tonal">
                    {{ domainLabel(row.domain) }}
                  </v-chip>
                </template>
              </v-list-item>
            </v-expansion-panel-title>

            <v-expansion-panel-text>
              <v-alert
                v-if="mappingEntityUnavailable(row)"
                class="mb-4"
                type="warning"
                variant="tonal"
                :title="t('mappings.errors.storedEntityTitle')"
                :text="t('mappings.errors.storedEntityText', { entityId: row.entityId })"
              />

              <v-row>
                <v-col cols="12">
                  <v-autocomplete
                    :model-value="row.entityId"
                    :label="t('mappings.fields.entity')"
                    :items="entityOptionsForRow(row)"
                    :item-title="entityOptionTitle"
                    item-value="entityId"
                    :item-props="entityItemProps"
                    :filter-keys="entityFilterKeys"
                    autocomplete="off"
                    :disabled="saving || haEntitiesLoading || Boolean(haEntitiesError) || loadedEntityCount === 0"
                    :loading="haEntitiesLoading"
                    :placeholder="t('mappings.placeholders.entity')"
                    :hint="t('mappings.hints.entity')"
                    persistent-hint
                    clearable
                    :no-data-text="t('mappings.empty.noMatchingEntities')"
                    @update:model-value="onEntityAutocompleteChange(row, $event)"
                  >
                    <template #item="{ props: itemProps, item }">
                      <v-list-item
                        v-bind="itemProps"
                        :title="entityOptionDisplayTitle(item)"
                        :subtitle="entityOptionMeta(item)"
                      />
                    </template>
                  </v-autocomplete>
                </v-col>

                <v-col cols="12" md="7">
                  <v-text-field
                    v-model.trim="row.name"
                    :label="t('mappings.fields.name')"
                    maxlength="32"
                    :disabled="saving"
                    :hint="t('mappings.hints.name')"
                    persistent-hint
                  />
                </v-col>

                <v-col cols="12" md="5">
                  <v-text-field
                    :model-value="domainZigbeeTarget(row.domain)"
                    :label="t('mappings.fields.presentation')"
                    :hint="t('mappings.hints.presentation')"
                    persistent-hint
                    readonly
                  >
                    <template #append-inner>
                      <v-chip size="small" color="secondary" variant="tonal">
                        {{ domainLabel(row.domain) }}
                      </v-chip>
                    </template>
                  </v-text-field>
                </v-col>
              </v-row>

              <template v-if="advancedMode">
                <v-divider class="my-4" />
                <div class="text-overline mb-3">{{ t('mappings.advanced.title') }}</div>
                <v-row>
                  <v-col cols="12" sm="6">
                    <v-text-field
                      v-model.number="row.endpointId"
                      :label="t('mappings.fields.endpoint')"
                      type="number"
                      min="1"
                      max="240"
                      :disabled="saving"
                      :hint="t('mappings.hints.endpoint')"
                      persistent-hint
                    />
                  </v-col>
                  <v-col v-if="row.domain === 'sensor'" cols="12" sm="6">
                    <v-select
                      v-model="row.sensorKind"
                      :label="t('mappings.fields.sensorKind')"
                      :items="sensorKindOptions"
                      :disabled="saving"
                      :hint="t('mappings.hints.sensorKind')"
                      persistent-hint
                    />
                  </v-col>
                </v-row>
              </template>

              <div class="d-flex justify-end mt-2">
                <v-btn color="error" variant="text" :disabled="saving" @click="removeRow(index)">
                  <template #prepend>
                    <Trash2 :size="17" />
                  </template>
                  {{ t('mappings.actions.remove') }}
                </v-btn>
              </div>
            </v-expansion-panel-text>
          </v-expansion-panel>
        </v-expansion-panels>

        <v-alert v-if="localValidation" class="mt-4" :text="localValidation" type="warning" variant="tonal" />
        <v-alert
          v-if="saveError"
          class="mt-4"
          :title="t('mappings.errors.saveTitle')"
          :text="saveError"
          type="error"
          variant="tonal"
          role="alert"
        />
      </v-card-text>

      <v-divider />
      <v-card-actions class="flex-wrap ga-2 px-4 py-3">
        <v-chip size="small" variant="tonal">
          {{ t('mappings.status.mappingCount', { count: rows.length }) }}
        </v-chip>
        <v-spacer />
        <v-btn variant="text" :disabled="saving || !dirty" @click="discardChanges">
          <template #prepend>
            <Undo2 :size="17" />
          </template>
          {{ t('mappings.actions.discard') }}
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
          {{ t('mappings.actions.save') }}
        </v-btn>
      </v-card-actions>
    </v-card>

    <v-snackbar v-model="removalSnackbarOpen" :timeout="8000" location="bottom end" color="surface-variant">
      {{ t('mappings.status.removed') }}
      <template #actions>
        <v-btn variant="text" @click="undoRemoval">
          {{ t('mappings.actions.undo') }}
        </v-btn>
      </template>
    </v-snackbar>
  </div>
</template>

"""Original deterministic data model for the game-free Mandy simulator.

Every catalog record and scene in this module is invented. References identify
objects in this Python model only; they are never addresses or game handles.
"""
from __future__ import annotations

from collections import deque
from copy import deepcopy
import math


class SimulationError(ValueError):
    def __init__(self, code: str, message: str):
        super().__init__(message)
        self.code = code.upper()
        self.message = message


def text(value, name, limit=96):
    if not isinstance(value, str) or not value or len(value) > limit or any(ord(c) < 32 for c in value):
        raise SimulationError('invalid_argument', f'{name} must be nonempty text of at most {limit} characters')
    return value


def vector(value, name):
    if (not isinstance(value, (list, tuple)) or len(value) != 3
            or any(type(n) not in (int, float) or not math.isfinite(n) or abs(n) > 1000000 for n in value)):
        raise SimulationError('invalid_argument', f'{name} must contain three finite coordinates within simulator bounds')
    return list(value)


CATALOG = (
    {'id': 'sim.actor.person', 'kind': 'model', 'name': 'Synthetic Person', 'category': 'People'},
    {'id': 'sim.actor.fox', 'kind': 'model', 'name': 'Synthetic Fox', 'category': 'Mammals'},
    {'id': 'sim.object.cube', 'kind': 'prop', 'name': 'Synthetic Blue Cube', 'category': 'Primitives'},
    {'id': 'sim.object.lamp', 'kind': 'prop', 'name': 'Synthetic Amber Lamp', 'category': 'Primitives'},
    {'id': 'sim.vehicle.cart', 'kind': 'vehicle', 'name': 'Synthetic Harbor Cart', 'category': 'Utility'},
    {'id': 'sim.vehicle.cycle', 'kind': 'vehicle', 'name': 'Synthetic Meadow Cycle', 'category': 'Cycles'},
)


class EventLog:
    """Bounded, independently consumed event stream with explicit loss counts."""
    def __init__(self, limit=128, subscription_limit=32):
        if type(limit) is not int or not 1 <= limit <= 4096:
            raise ValueError('Event limit must be 1..4096')
        self.limit = limit
        self.subscription_limit = subscription_limit
        self.events = deque(maxlen=limit)
        self.sequence = 0
        self.subscriptions = {}
        self.counter = 0

    def emit(self, event, payload=None):
        self.sequence += 1
        row = {'sequence': self.sequence, 'event': text(event, 'event'), 'payload': deepcopy(payload or {})}
        self.events.append(row)
        return deepcopy(row)

    def subscribe(self, owner, event=None, *, replay=False):
        if len(self.subscriptions) >= self.subscription_limit:
            raise SimulationError('capacity', 'Simulator subscription limit reached')
        if event is not None:
            text(event, 'event')
        self.counter += 1
        token = f'subscription-{self.counter}'
        cursor = (self.events[0]['sequence'] - 1) if replay and self.events else self.sequence
        self.subscriptions[token] = {'owner': owner, 'event': event, 'cursor': cursor}
        return token

    def poll(self, owner, token, limit=32):
        if type(limit) is not int or not 1 <= limit <= 128:
            raise SimulationError('invalid_argument', 'Event page limit must be 1..128')
        state = self.subscriptions.get(token)
        if state is None or state['owner'] != owner:
            raise SimulationError('stale_reference', 'Subscription is unavailable to this client')
        oldest = self.events[0]['sequence'] if self.events else self.sequence + 1
        dropped = max(0, oldest - state['cursor'] - 1)
        rows = []
        for row in self.events:
            if row['sequence'] <= state['cursor']:
                continue
            state['cursor'] = row['sequence']
            if state['event'] in (None, row['event']):
                rows.append(deepcopy(row))
                if len(rows) == limit:
                    break
        return {'events': rows, 'dropped': dropped, 'cursor': state['cursor']}

    def release(self, owner):
        removed = [key for key, state in self.subscriptions.items() if state['owner'] == owner]
        for key in removed:
            del self.subscriptions[key]
        return len(removed)


class SyntheticWorld:
    def __init__(self, session, *, generation=1, ready=True, entity_limit=128, panel_limit=32, event_limit=128):
        self.session = text(session, 'session')
        self.generation = generation
        self.entity_limit = entity_limit
        self.panel_limit = panel_limit
        self.events = EventLog(event_limit)
        self.catalog = deepcopy(list(CATALOG))
        self.entities = {}
        self.scenes = {}
        self.panels = {}
        self.counter = 0
        self.actor_generation = 1
        self.time_hour = 12.0
        self.weather = 'synthetic.clear'
        self.player = {'model': 'sim.actor.person', 'position': [0.0, 0.0, 0.0], 'health': 100}
        if ready:
            self.events.emit('session.ready', {'session': session, 'synthetic': True})

    def player_ref(self):
        return {'session_id': self.session, 'id': f'player-{self.actor_generation}',
                'generation': self.generation, 'kind': 'actor'}

    def reference(self, key):
        row = self.entities[key]
        return {'session_id': self.session, 'id': key, 'generation': self.generation, 'kind': row['kind']}

    def resolve(self, reference, owner=None):
        if (not isinstance(reference, dict) or set(reference) != {'session_id', 'id', 'generation', 'kind'}
                or not isinstance(reference['id'], str) or type(reference['generation']) is not int):
            raise SimulationError('invalid_argument', 'Entity reference is not a valid opaque simulator identity')
        if reference.get('session_id') != self.session or reference.get('generation') != self.generation:
            raise SimulationError('stale_reference', 'Entity belongs to a different simulator session')
        if reference.get('id', '').startswith('player-'):
            if reference != self.player_ref():
                raise SimulationError('stale_reference', 'Player reference expired after an actor change')
            return self.player
        key = reference.get('id')
        row = self.entities.get(key)
        if row is None or reference != self.reference(key):
            raise SimulationError('stale_reference', 'Entity reference has expired')
        if owner is not None and row['owner'] != owner:
            raise SimulationError('permission_denied', 'Entity is owned by a different client')
        return row

    def catalog_search(self, kind=None, query='', category=None, offset=0, limit=25):
        if not isinstance(query, str) or len(query) > 256:
            raise SimulationError('invalid_argument', 'Catalog query must be text of at most 256 characters')
        if type(offset) is not int or offset < 0 or type(limit) is not int or not 1 <= limit <= 100:
            raise SimulationError('invalid_argument', 'Catalog offset/limit are invalid')
        rows = [deepcopy(row) for row in self.catalog
                if (kind is None or row['kind'] == kind)
                and (category is None or row['category'] == category)
                and query.casefold() in (row['name'] + ' ' + row['id']).casefold()]
        rows.sort(key=lambda row: row['id'])
        return {'items': rows[offset:offset + limit], 'total': len(rows),
                'offset': offset, 'next_offset': offset + limit if offset + limit < len(rows) else None,
                'provenance': 'invented-simulator-fixtures', 'generation': 1}

    def create_entity(self, owner, logical_id, catalog_id, position, rotation=None):
        text(logical_id, 'logical_id')
        records = [row for row in self.catalog if row['id'] == catalog_id]
        if len(records) != 1:
            raise SimulationError('unavailable', 'Exact synthetic catalog identifier not found')
        if len(self.entities) >= self.entity_limit:
            raise SimulationError('capacity', 'Simulator entity limit reached')
        if any(row['owner'] == owner and row['logical_id'] == logical_id for row in self.entities.values()):
            raise SimulationError('conflict', 'Client already owns that logical entity ID')
        position, rotation = vector(position, 'position'), vector([0, 0, 0] if rotation is None else rotation, 'rotation')
        self.counter += 1
        key = f'entity-{self.counter}'
        kind = {'model': 'actor', 'prop': 'object', 'vehicle': 'vehicle'}[records[0]['kind']]
        self.entities[key] = {'owner': owner, 'logical_id': logical_id, 'catalog_id': catalog_id,
                              'kind': kind, 'generation': 1, 'position': position, 'rotation': rotation}
        reference = self.reference(key)
        self.events.emit('entity.created', {'owner': owner, 'entity': reference})
        return reference

    def remove_entity(self, owner, reference):
        row = self.resolve(reference, owner)
        if row is self.player:
            raise SimulationError('permission_denied', 'Clients do not own the simulator player')
        del self.entities[reference['id']]
        self.events.emit('entity.removed', {'owner': owner, 'entity': reference})

    def show_panel(self, owner, panel_id, title, body=''):
        text(panel_id, 'panel_id'); text(title, 'title', 128)
        if not isinstance(body, str) or len(body) > 4096:
            raise SimulationError('invalid_argument', 'Panel body exceeds its text limit')
        key = (owner, panel_id)
        if key not in self.panels and len(self.panels) >= self.panel_limit:
            raise SimulationError('capacity', 'Simulator panel limit reached')
        self.panels[key] = {'owner': owner, 'id': panel_id, 'title': title, 'body': body}
        self.events.emit('ui.panel.changed', {'owner': owner, 'panel_id': panel_id})
        return deepcopy(self.panels[key])

    def load_scene(self, owner, document):
        if (not isinstance(document, dict) or set(document) != {'schemaVersion', 'id', 'entities'}
                or type(document['schemaVersion']) is not int or document['schemaVersion'] != 1):
            raise SimulationError('invalid_argument', 'Synthetic scene requires schemaVersion, id and entities')
        scene_id = text(document['id'], 'scene.id')
        entities = document['entities']
        if not isinstance(entities, list) or len(entities) > 128:
            raise SimulationError('invalid_argument', 'Synthetic scene must contain at most 128 entity specifications')
        if (owner, scene_id) in self.scenes:
            raise SimulationError('conflict', 'Scene is already loaded by this client')
        if len(self.entities) + len(entities) > self.entity_limit:
            raise SimulationError('capacity', 'Synthetic scene would exceed the entity limit')
        normalized, identifiers = [], set()
        owned_ids = {row['logical_id'] for row in self.entities.values() if row['owner'] == owner}
        for item in entities:
            if not isinstance(item, dict) or set(item) - {'id', 'catalog_id', 'position', 'rotation'} or not {'id', 'catalog_id', 'position'} <= set(item):
                raise SimulationError('invalid_argument', 'Scene entity specification has missing or unknown fields')
            logical_id = text(item['id'], 'entity.id')
            if logical_id in identifiers or logical_id in owned_ids:
                raise SimulationError('conflict', 'Scene entity IDs must be unique for this client')
            if not any(row['id'] == item['catalog_id'] for row in self.catalog):
                raise SimulationError('unavailable', 'Scene references an unavailable synthetic catalog item')
            identifiers.add(logical_id)
            normalized.append({'id': logical_id, 'catalog_id': item['catalog_id'],
                               'position': vector(item['position'], 'position'),
                               'rotation': vector(item.get('rotation', [0, 0, 0]), 'rotation')})
        # All inputs/capacity are checked before the first object is committed.
        refs = [self.create_entity(owner, item['id'], item['catalog_id'], item['position'], item['rotation'])
                for item in normalized]
        self.scenes[(owner, scene_id)] = {'schemaVersion': 1, 'id': scene_id, 'entities': normalized, 'references': refs}
        self.events.emit('scene.loaded', {'owner': owner, 'scene_id': scene_id, 'count': len(refs)})
        return {'id': scene_id, 'entities': deepcopy(refs), 'synthetic': True}

    def export_scene(self, owner, scene_id):
        scene = self.scenes.get((owner, scene_id))
        if scene is None:
            raise SimulationError('unavailable', 'Scene is not owned by this client')
        entities = []
        for ref in scene['references']:
            row = self.resolve(ref, owner)
            entities.append({'id': row['logical_id'], 'catalog_id': row['catalog_id'],
                             'position': deepcopy(row['position']), 'rotation': deepcopy(row['rotation'])})
        return {'schemaVersion': 1, 'id': scene_id, 'entities': entities}

    def clear_scene(self, owner, scene_id):
        scene = self.scenes.get((owner, scene_id))
        if scene is None:
            raise SimulationError('unavailable', 'Scene is not owned by this client')
        for reference in scene['references']:
            if reference['id'] in self.entities:
                self.remove_entity(owner, reference)
        del self.scenes[(owner, scene_id)]
        self.events.emit('scene.unloaded', {'owner': owner, 'scene_id': scene_id})

    def release_owner(self, owner):
        entities = [key for key, row in self.entities.items() if row['owner'] == owner]
        for key in entities:
            self.remove_entity(owner, self.reference(key))
        panels = [key for key in self.panels if key[0] == owner]
        scenes = [key for key in self.scenes if key[0] == owner]
        for key in panels:
            del self.panels[key]
        for key in scenes:
            del self.scenes[key]
        subscriptions = self.events.release(owner)
        return {'entities': len(entities), 'panels': len(panels), 'scenes': len(scenes), 'subscriptions': subscriptions}

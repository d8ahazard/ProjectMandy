"""Original semantic action registry. Availability always belongs to the host.

Entries describe contracts, not a promise that every host implements them.
Simulator-only contracts never imply a live game capability.
"""
from __future__ import annotations

from dataclasses import dataclass, field
import copy
import math
import json
import re
from types import MappingProxyType
from typing import Any, Iterable, Mapping

from .errors import SDKError

API_VERSION = 1
SDK_VERSION = '0.1.0'
IDENTIFIER = re.compile(r'[A-Za-z0-9][A-Za-z0-9_.:-]{0,127}\Z')
_MISSING = object()


@dataclass(frozen=True)
class ArgumentSpec:
    type: str
    required: bool = True
    minimum: float | None = None
    maximum: float | None = None
    max_length: int | None = None
    enum: tuple[str, ...] = ()
    default: Any = field(default=_MISSING, repr=False)
    units: str | None = None

    def to_dict(self):
        value = {'type': self.type, 'required': self.required}
        for key in ('minimum', 'maximum', 'max_length', 'units'):
            item = getattr(self, key)
            if item is not None:
                value[key] = item
        if self.enum:
            value['enum'] = list(self.enum)
        if self.default is not _MISSING:
            value['default'] = copy.deepcopy(self.default)
        return value


@dataclass(frozen=True)
class CapabilitySpec:
    id: str
    title: str
    description: str
    arguments: Mapping[str, ArgumentSpec]
    required_permissions: tuple[str, ...] = ()
    contexts: tuple[str, ...] = ('local-story', 'simulator')
    side_effects: str = 'read'
    requires_ready: bool = False
    implementation: str = 'existing-trainer'
    introduced: str = SDK_VERSION
    cleanup: str = 'No temporary resource ownership.'

    @property
    def permissions(self):
        return self.required_permissions

    def to_dict(self):
        return {'id': self.id, 'title': self.title, 'description': self.description,
                'arguments': {k: v.to_dict() for k, v in self.arguments.items()},
                'required_permissions': list(self.required_permissions),
                'contexts': list(self.contexts), 'side_effects': self.side_effects,
                'requires_ready': self.requires_ready, 'implementation': self.implementation,
                'introduced': self.introduced, 'cleanup': self.cleanup}


def _spec(id, title, description, arguments=None, permission=None, *, effects='read',
          ready=False, simulator=False, cleanup='No temporary resource ownership.', contexts=None):
    return CapabilitySpec(id, title, description, MappingProxyType(arguments or {}),
                          (permission,) if permission else (),
                          contexts or (('simulator',) if simulator else ('local-story', 'simulator')),
                          effects, ready, 'simulator-only' if simulator else 'existing-trainer',
                          cleanup=cleanup)


_ROWS = (
    _spec('session.describe', 'Describe session', 'Read the current adapter and session identity.',
          contexts=('local-story', 'simulator', 'unknown')),
    _spec('catalog.search', 'Search local catalog', 'Search an existing immutable metadata index.', {
        'kind': ArgumentSpec('string', enum=('vehicle', 'model', 'animal', 'clothing', 'weapon', 'prop', 'location')),
        'query': ArgumentSpec('string', False, max_length=128, default=''),
        'limit': ArgumentSpec('integer', False, minimum=1, maximum=100, default=20),
        'cursor': ArgumentSpec('string', False, max_length=256, default='')}, 'catalog.read'),
    _spec('trainer.menu.open', 'Open trainer', 'Open the shared trainer presentation.', permission='ui.menu',
          effects='ui', contexts=('local-story', 'simulator', 'unknown')),
    _spec('trainer.menu.close', 'Close trainer', 'Close the shared trainer presentation and release its input.',
          permission='ui.menu', effects='ui', contexts=('local-story', 'simulator', 'unknown')),
    _spec('character.health.read', 'Read health', 'Read current health and any supported maximum.',
          permission='character.read'),
    _spec('character.health.refill', 'Refill health', 'Request a health refill for the qualified current actor.',
          permission='character.modify', effects='gameplay', ready=True),
    _spec('character.invincibility.set', 'Set invincibility', 'Set qualified actor protection.',
          {'enabled': ArgumentSpec('boolean')}, 'character.modify', effects='gameplay', ready=True,
          cleanup='Host releases only the override owned by this client.'),
    _spec('vehicle.repair', 'Repair current vehicle', 'Repair the qualified current vehicle.',
          permission='vehicle.modify', effects='gameplay', ready=True),
    _spec('world.time.set', 'Set clock time', 'Set world clock hour and minute.', {
        'hour': ArgumentSpec('integer', minimum=0, maximum=23, units='hour-of-day'),
        'minute': ArgumentSpec('integer', minimum=0, maximum=59, units='minute')},
          'world.modify', effects='gameplay', ready=True),
    _spec('powers.equip.set', 'Equip powers', 'Equip or holster the supported powers controller.',
          {'enabled': ArgumentSpec('boolean')}, 'powers.use', effects='gameplay', ready=True,
          cleanup='Release client-owned inputs and held effects on close or actor handoff.'),
    _spec('world.snapshot', 'Read synthetic world', 'Read the simulator world snapshot.',
          permission='world.read', simulator=True),
    _spec('scene.load', 'Load original scene', 'Load a bounded original scene owned by this client.',
          {'scene': ArgumentSpec('object')}, 'scene.owned', effects='gameplay', ready=True,
          simulator=True, cleanup='Remove only scene objects owned by the client.'),
    _spec('scene.clear', 'Clear owned scene', 'Remove only scene objects owned by this client.',
          permission='scene.owned', effects='gameplay', ready=True, simulator=True),
    _spec('ui.panel.show', 'Show creator panel', 'Show an original simulator panel owned by the client.', {
        'id': ArgumentSpec('string', max_length=64), 'title': ArgumentSpec('string', max_length=80),
        'text': ArgumentSpec('string', max_length=1024)}, 'ui.panel', effects='ui', simulator=True),
    _spec('ui.panel.hide', 'Hide creator panel', 'Remove a panel owned by this client.',
          {'id': ArgumentSpec('string', max_length=64)}, 'ui.panel', effects='ui', simulator=True),
    _spec('events.subscribe', 'Subscribe to events', 'Register a bounded simulator event subscription.', {
        'subscription': ArgumentSpec('string', max_length=64),
        'event': ArgumentSpec('string', enum=('session.ready', 'scene.loaded', 'actor.changed'))},
          'events.read', effects='session-resource', simulator=True,
          cleanup='Unsubscribe and release queued events on client close.'),
    _spec('events.poll', 'Read subscribed events', 'Read already queued events without advancing the world.',
          {'subscription': ArgumentSpec('string', max_length=64)}, 'events.read', simulator=True),
    _spec('events.unsubscribe', 'Unsubscribe', 'Release one subscription owned by this client.',
          {'subscription': ArgumentSpec('string', max_length=64)}, 'events.read',
          effects='session-resource', simulator=True),
)
REGISTRY = MappingProxyType({row.id: row for row in _ROWS})


def capability_spec(capability_id: str) -> CapabilitySpec:
    if not isinstance(capability_id, str) or capability_id not in REGISTRY:
        raise SDKError('UNKNOWN_CAPABILITY', 'This capability is not in the supported SDK contract.')
    return REGISTRY[capability_id]


def _json_value(value, depth=0):
    if depth > 16:
        raise SDKError('BAD_ARGUMENT', 'Arguments exceed their nesting bound.')
    if value is None or type(value) in (bool, int, str):
        if isinstance(value, str) and (len(value) > 4096 or '\0' in value):
            raise SDKError('BAD_ARGUMENT', 'A text argument is too long or contains NUL.')
        return
    if type(value) is float and math.isfinite(value):
        return
    if isinstance(value, dict):
        if len(value) > 256 or any(not isinstance(k, str) for k in value):
            raise SDKError('BAD_ARGUMENT', 'Object fields exceed their supported bound.')
        for k, item in value.items():
            _json_value(k, depth + 1)
            _json_value(item, depth + 1)
        return
    if isinstance(value, list) and len(value) <= 256:
        for item in value:
            _json_value(item, depth + 1)
        return
    raise SDKError('BAD_ARGUMENT', 'Arguments must contain bounded finite JSON values.')


def _vector(value):
    if not isinstance(value, dict) or set(value) != {'x', 'y', 'z'}:
        raise SDKError('BAD_ARGUMENT', 'Scene vectors require x, y and z.')
    if any(type(v) not in (int, float) or abs(v) > 1_000_000 or not math.isfinite(v) for v in value.values()):
        raise SDKError('BAD_ARGUMENT', 'Scene vectors require finite bounded coordinates.')


def _scene(value):
    if set(value) != {'schemaVersion', 'id', 'objects'} or value['schemaVersion'] != 1 or type(value['schemaVersion']) is not int:
        raise SDKError('BAD_ARGUMENT', 'Scene schemaVersion, id and objects are required.')
    if not isinstance(value['id'], str) or not IDENTIFIER.fullmatch(value['id']):
        raise SDKError('BAD_ARGUMENT', 'Scene identity is invalid.')
    objects = value['objects']
    if not isinstance(objects, list) or len(objects) > 128:
        raise SDKError('BAD_ARGUMENT', 'Scenes support at most 128 original objects.')
    seen = set()
    for item in objects:
        if not isinstance(item, dict) or not {'id', 'model', 'position'} <= set(item) or set(item) - {'id', 'model', 'position', 'rotation'}:
            raise SDKError('BAD_ARGUMENT', 'Scene objects require id, model and position, with optional rotation.')
        for key in ('id', 'model'):
            if not isinstance(item[key], str) or not IDENTIFIER.fullmatch(item[key]):
                raise SDKError('BAD_ARGUMENT', 'Scene object and model identities must be exact identifiers.')
        if item['id'] in seen:
            raise SDKError('BAD_ARGUMENT', 'Scene object identities must be unique.')
        seen.add(item['id'])
        _vector(item['position'])
        if 'rotation' in item:
            _vector(item['rotation'])


def validate_arguments(capability_id: str, arguments: Mapping | None = None) -> dict:
    spec = capability_spec(capability_id)
    arguments = {} if arguments is None else arguments
    if not isinstance(arguments, Mapping):
        raise SDKError('BAD_ARGUMENT', 'Capability arguments must be an object.')
    if set(arguments) - set(spec.arguments):
        raise SDKError('BAD_ARGUMENT', 'This capability received an unsupported argument.')
    result = {}
    for name, rule in spec.arguments.items():
        if name not in arguments:
            if rule.required:
                raise SDKError('BAD_ARGUMENT', f'Missing required argument: {name}.')
            if rule.default is not _MISSING:
                result[name] = copy.deepcopy(rule.default)
            continue
        value = arguments[name]
        valid = ((rule.type == 'string' and type(value) is str) or
                 (rule.type == 'integer' and type(value) is int) or
                 (rule.type == 'number' and type(value) in (int, float) and math.isfinite(value)) or
                 (rule.type == 'boolean' and type(value) is bool) or
                 (rule.type == 'object' and isinstance(value, dict)))
        if not valid:
            raise SDKError('BAD_ARGUMENT', f'Argument {name} requires {rule.type}.')
        if rule.enum and value not in rule.enum:
            raise SDKError('BAD_ARGUMENT', f'Argument {name} is not a supported value.')
        if rule.max_length is not None and len(value) > rule.max_length:
            raise SDKError('BAD_ARGUMENT', f'Argument {name} is too long.')
        if rule.minimum is not None and value < rule.minimum or rule.maximum is not None and value > rule.maximum:
            raise SDKError('BAD_ARGUMENT', f'Argument {name} is outside its supported bounds.')
        _json_value(value)
        if name in ('id', 'subscription') and (not value or not IDENTIFIER.fullmatch(value)):
            raise SDKError('BAD_ARGUMENT', f'Argument {name} must be an exact identifier.')
        result[name] = copy.deepcopy(value)
    if capability_id == 'scene.load':
        _scene(result['scene'])
    return result


def validate_session(value: Mapping) -> dict:
    required = {'api_version', 'session_id', 'generation', 'context', 'ready', 'adapter', 'build'}
    if not isinstance(value, Mapping) or not required <= set(value):
        raise SDKError('BAD_SESSION', 'The host did not provide a complete session description.')
    if type(value['api_version']) is not int or value['api_version'] != API_VERSION:
        raise SDKError('UNSUPPORTED_API', 'This host does not implement SDK protocol 1.')
    if not isinstance(value['session_id'], str) or not IDENTIFIER.fullmatch(value['session_id']):
        raise SDKError('BAD_SESSION', 'Session identity is invalid.')
    if type(value['generation']) is not int or value['generation'] < 0 or type(value['ready']) is not bool:
        raise SDKError('BAD_SESSION', 'Session generation or readiness is invalid.')
    if value['context'] not in ('unknown', 'local-story', 'simulator'):
        raise SDKError('UNSUPPORTED_CONTEXT', 'This session context is outside the SDK contract.')
    if any(not isinstance(value[k], str) or len(value[k]) > 256 for k in ('adapter', 'build')):
        raise SDKError('BAD_SESSION', 'Adapter and build identity must be bounded text.')
    return copy.deepcopy(dict(value))


def validate_request(request: Mapping, session: Mapping | None = None,
                     permissions: Iterable[str] | None = None) -> dict:
    required = {'api_version', 'id', 'client_id', 'token', 'session_id', 'generation', 'capability', 'arguments'}
    if not isinstance(request, Mapping) or set(request) != required:
        raise SDKError('BAD_REQUEST', 'A complete typed request envelope is required.')
    if type(request['api_version']) is not int or request['api_version'] != API_VERSION:
        raise SDKError('UNSUPPORTED_API', 'This request requires an unsupported protocol.')
    for key in ('id', 'client_id', 'session_id'):
        if not isinstance(request[key], str) or not IDENTIFIER.fullmatch(request[key]):
            raise SDKError('BAD_REQUEST', f'Request {key} is invalid.')
    if not isinstance(request['token'], str) or not 16 <= len(request['token']) <= 256 or '\0' in request['token']:
        raise SDKError('BAD_REQUEST', 'A host-issued scoped lease token is required.')
    if type(request['generation']) is not int or request['generation'] < 0:
        raise SDKError('BAD_REQUEST', 'Request generation must be a nonnegative integer.')
    spec = capability_spec(request['capability'])
    result = dict(request, arguments=validate_arguments(spec.id, request['arguments']))
    if permissions is not None and not set(spec.required_permissions) <= set(permissions):
        raise SDKError('PERMISSION_DENIED', 'This client has not been granted the capability permissions.')
    if session is not None:
        current = validate_session(session)
        if (current['session_id'], current['generation']) != (request['session_id'], request['generation']):
            raise SDKError('STALE_SESSION', 'The pinned session changed; do not retarget an outstanding action.')
        if current['context'] not in spec.contexts:
            raise SDKError('UNSUPPORTED_CONTEXT', 'This capability is unavailable in the current session context.')
        if spec.requires_ready and not current['ready']:
            raise SDKError('NOT_READY', 'The session is not ready for gameplay changes.')
        if spec.side_effects == 'gameplay' and current.get('qualification') != (
                'synthetic' if current['context'] == 'simulator' else 'qualified'):
            raise SDKError('NOT_QUALIFIED', 'Gameplay changes require an explicitly qualified session.')
    try:
        size = len(json.dumps(result, allow_nan=False).encode('utf-8'))
    except (ValueError, TypeError, RecursionError) as error:
        raise SDKError('BAD_REQUEST', 'Request must contain bounded finite JSON values.') from error
    if size > 65536:
        raise SDKError('BAD_REQUEST', 'Request exceeds the 64 KiB bound.')
    return result


def export_registry() -> dict:
    return {'schema': 'ProjectMandy.CapabilityRegistry', 'api_version': API_VERSION,
            'sdk_version': SDK_VERSION, 'capabilities': [row.to_dict() for row in REGISTRY.values()]}

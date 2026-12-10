"""Deterministic SDK host with explicit identities, scopes and owned cleanup.

This models behavior for creator tools. It never discovers or attaches to a
process, reads an installation, loads native code, or supplies gameplay proof.
"""
from __future__ import annotations

from copy import deepcopy
import hashlib
import hmac
import json
import math
import secrets

from projectmandy_sdk import API_VERSION, REGISTRY, capability_spec, validate_request

from .world import SimulationError, SyntheticWorld, text


TERMINAL = frozenset({'completed', 'refused', 'cancelled', 'failed'})
ASYNC = frozenset({'character.health.refill', 'character.invincibility.set',
                   'vehicle.repair', 'world.time.set', 'powers.equip.set'})


class SimulatorHost:
    """One single-threaded synthetic session; token entropy is intentionally real.

    ``advance(seconds)`` is an injectable sleep function for ``Client.wait``.
    ``advance(ticks=N)`` advances N synthetic 60 Hz updates. Wall-clock time
    never advances a job, and status queries never submit or advance anything.
    """
    def __init__(self, seed=0, context='simulator', *, ready=True,
                 request_limit=256, client_limit=32, entity_limit=128,
                 event_limit=128, pending_limit=32):
        if type(seed) is not int or not 0 <= seed <= 2**32 - 1:
            raise ValueError('Simulator seed must be a 32-bit unsigned integer')
        for name, value, upper in (('request_limit', request_limit, 4096),
                                   ('client_limit', client_limit, 128),
                                   ('entity_limit', entity_limit, 1024),
                                   ('pending_limit', pending_limit, 256)):
            if type(value) is not int or not 1 <= value <= upper:
                raise ValueError(f'{name} must be 1..{upper}')
        self.seed = seed
        self.session_id = f'mandy-simulator-{seed}'
        self.generation = 1
        self.context = context
        self.ready = bool(ready)
        self.qualification = 'synthetic' if context == 'simulator' else 'qualified' if context == 'local-story' else 'unknown'
        self.request_limit = request_limit
        self.client_limit = client_limit
        self.pending_limit = pending_limit
        self.entity_limit = entity_limit
        self.event_limit = event_limit
        self.now = 0.0
        self._clients = {}
        self._serial = 0
        self._requests = {}
        self._jobs = {}
        self._faults = {}
        self._busy = {}
        self._leases = {}
        self._subscriptions = {}
        self._applied = 0
        self._new_world()

    def _new_world(self):
        self.world = SyntheticWorld(self.session_id, generation=self.generation, ready=self.ready,
                                    entity_limit=self.entity_limit, event_limit=self.event_limit)
        self.world.player['invincible'] = False
        self.world.player['powers_equipped'] = False
        self.vehicle = {'present': True, 'driver': True, 'health': 55}

    def describe(self):
        return {'api_version': API_VERSION, 'session_id': self.session_id,
                'generation': self.generation, 'context': self.context,
                'ready': self.ready, 'adapter': 'mandy-simulator',
                'build': 'synthetic-v1', 'actor_id': f'player-{self.world.actor_generation}',
                'qualification': self.qualification,
                'qualification_scope': 'synthetic host model only; no live game qualification',
                'evidence': 'synthetic'}

    def capabilities(self):
        output = []
        values = REGISTRY.values()
        for spec in values:
            reason = ''
            if spec.contexts and self.context not in spec.contexts:
                reason = 'Unavailable in the current simulated session context'
            elif spec.requires_ready and not self.ready:
                reason = 'The simulated world is not ready'
            elif spec.side_effects == 'gameplay' and self.qualification != ('synthetic' if self.context == 'simulator' else 'qualified'):
                reason = 'The simulated session is not qualified for gameplay mutations'
            output.append({'id': spec.id, 'available': not bool(reason), 'reason': reason,
                           'evidence': 'synthetic'})
        return output

    def open_client(self, client_id, permissions):
        text(client_id, 'client_id', 64)
        if client_id in self._clients:
            raise SimulationError('CONFLICT', 'A client with this ID is already open')
        if len(self._clients) >= self.client_limit:
            raise SimulationError('CAPACITY', 'Simulator client limit reached')
        if not isinstance(permissions, (list, tuple)) or any(not isinstance(p, str) for p in permissions):
            raise SimulationError('BAD_ARGUMENT', 'Permissions must be a list or tuple of scope strings')
        values = REGISTRY.values()
        known = {p for spec in values for p in spec.required_permissions}
        if set(permissions) - known:
            raise SimulationError('PERMISSION_DENIED', 'An unknown permission was requested')
        self._serial += 1
        token = secrets.token_urlsafe(24)
        self._clients[client_id] = {'token': token, 'permissions': tuple(sorted(set(permissions))),
                                    'owner': f'{client_id}@{self._serial}'}
        return {'client_id': client_id, 'token': token}

    def _client(self, client_id, token):
        state = self._clients.get(client_id) if isinstance(client_id, str) else None
        if (state is None or not isinstance(token, str)
                or not hmac.compare_digest(state['token'], token)):
            raise SimulationError('PERMISSION_DENIED', 'Client token is invalid or expired')
        return state

    def _receipt(self, request, state, *, result=None, error=None, cleanup='not-required', verified=False):
        return {'api_version': API_VERSION, 'id': request.get('id', ''),
                'client_id': request.get('client_id', ''),
                'session_id': request.get('session_id', self.session_id),
                'generation': request.get('generation', self.generation),
                'capability': request.get('capability', ''), 'state': state,
                'result': deepcopy(result) if result is not None else {}, 'error': deepcopy(error),
                'verified': bool(verified), 'cleanup': cleanup,
                'job_id': request.get('id', '')}

    def _error(self, request, code, message, state='refused', cleanup='not-required'):
        return self._receipt(request, state, error={'code': code, 'message': message}, cleanup=cleanup)

    @staticmethod
    def _fingerprint(request):
        # Do not record credentials in receipts or diagnostic fingerprints.
        selected = {k: v for k, v in request.items() if k != 'token'}
        return hashlib.sha256(json.dumps(selected, sort_keys=True, allow_nan=False,
                                         separators=(',', ':')).encode('utf-8')).hexdigest()

    @staticmethod
    def _error_fields(error):
        return getattr(error, 'code', 'BAD_ARGUMENT'), getattr(error, 'message', str(error))

    def submit(self, request):
        if not isinstance(request, dict):
            return self._error({}, 'BAD_ARGUMENT', 'Request must be an object')
        try:
            bounded = validate_request(request)
            client = self._client(request.get('client_id'), request.get('token'))
            if request.get('session_id') != self.session_id or request.get('generation') != self.generation:
                return self._error(request, 'STALE_SESSION', 'Session identity or generation has changed')
            fingerprint = self._fingerprint(bounded)
            key = (client['owner'], request.get('id'))
            existing = self._requests.get(key)
            if existing:
                if existing['fingerprint'] != fingerprint:
                    return self._error(request, 'CONFLICT', 'Request ID was already used with different arguments')
                return deepcopy(existing['receipt'])
            if len(self._requests) >= self.request_limit:
                return self._error(request, 'CAPACITY', 'Request history is full; no mutation was submitted')
            normalized = validate_request(bounded, self.describe(), client['permissions'])
            capability = normalized['capability']
            arguments = normalized['arguments']
            entry = {'fingerprint': fingerprint, 'request': normalized,
                     'owner': client['owner'], 'actor_generation': self.world.actor_generation}
            self._requests[key] = entry
            if capability in ASYNC:
                if len(self._jobs) >= self.pending_limit:
                    entry['receipt'] = self._error(request, 'CAPACITY', 'Pending-job limit reached')
                else:
                    domain = 'vehicle' if capability.startswith('vehicle.') else 'world' if capability.startswith('world.') else 'player'
                    lease_key = {'world.time.set': 'time', 'character.invincibility.set': 'invincibility',
                                 'powers.equip.set': 'powers'}.get(capability)
                    if domain in self._busy or (lease_key in self._leases and self._leases[lease_key]['owner'] != client['owner']):
                        entry['receipt'] = self._error(request, 'CONFLICT', 'Another operation owns this simulated resource')
                    else:
                        fault = self._faults.pop(capability, {'state': 'completed', 'delay': 2 / 60, 'apply': True})
                        entry.update(domain=domain, fault=fault, due=self.now + fault['delay'], applied=False)
                        entry['receipt'] = self._receipt(request, 'accepted', cleanup='pending')
                        self._jobs[key] = entry
                        self._busy[domain] = key
            else:
                result = self._apply(capability, arguments, client['owner'])
                entry['receipt'] = self._receipt(request, 'completed', result=result, verified=True)
            return deepcopy(entry['receipt'])
        except (ValueError, TypeError, KeyError) as error:
            code, message = self._error_fields(error)
            receipt = self._error(request, code, message)
            # A valid registered request that failed on application still has
            # an immutable terminal receipt; do not leave an incomplete ledger.
            if 'key' in locals() and key in self._requests:
                self._requests[key]['receipt'] = receipt
            return receipt

    def _apply(self, capability, args, owner):
        if capability == 'session.describe':
            return self.describe()
        if capability == 'catalog.search':
            cursor = args.get('cursor', '')
            try:
                offset = int(cursor) if cursor else 0
            except ValueError as error:
                raise SimulationError('BAD_ARGUMENT', 'Simulator catalog cursor is invalid') from error
            kind = args['kind']
            result = self.world.catalog_search('model' if kind == 'animal' else kind, args.get('query', ''),
                                               'Mammals' if kind == 'animal' else None,
                                               offset=offset, limit=args.get('limit', 20))
            result['next_cursor'] = str(result['next_offset']) if result['next_offset'] is not None else None
            return result
        if capability == 'world.snapshot':
            return self.snapshot()
        if capability == 'character.health.read':
            return {'health': self.world.player['health'], 'maximum': 100,
                    'actor': self.world.player_ref(), 'synthetic': True}
        if capability == 'trainer.menu.open':
            return self.world.show_panel(owner, 'trainer', 'Mandy Simulator Trainer')
        if capability == 'trainer.menu.close':
            removed = self.world.panels.pop((owner, 'trainer'), None) is not None
            return {'closed': removed, 'synthetic': True}
        if capability == 'ui.panel.show':
            return self.world.show_panel(owner, args['id'], args['title'], args.get('text', ''))
        if capability == 'ui.panel.hide':
            return {'hidden': self.world.panels.pop((owner, args['id']), None) is not None, 'synthetic': True}
        if capability == 'scene.load':
            scene = args['scene']
            converted = {'schemaVersion': scene['schemaVersion'], 'id': scene['id'], 'entities': [
                {'id': item['id'], 'catalog_id': item['model'],
                 'position': [item['position'][n] for n in ('x', 'y', 'z')],
                 'rotation': [item.get('rotation', {}).get(n, 0) for n in ('x', 'y', 'z')]}
                for item in scene['objects']]}
            return self.world.load_scene(owner, converted)
        if capability == 'scene.clear':
            names = [scene_id for client, scene_id in self.world.scenes if client == owner]
            for scene_id in names:
                self.world.clear_scene(owner, scene_id)
            return {'cleared': len(names), 'synthetic': True}
        if capability == 'events.subscribe':
            key = (owner, args['subscription'])
            if key in self._subscriptions:
                raise SimulationError('CONFLICT', 'Subscription ID is already owned')
            token = self.world.events.subscribe(owner, args['event'],
                                                replay=self.ready and args['event'] == 'session.ready')
            self._subscriptions[key] = token
            return {'subscription': args['subscription'], 'synthetic': True}
        if capability in ('events.poll', 'events.unsubscribe'):
            key = (owner, args['subscription'])
            if key not in self._subscriptions:
                raise SimulationError('STALE_REFERENCE', 'Subscription does not belong to this client')
            token = self._subscriptions[key]
            if capability == 'events.poll':
                return self.world.events.poll(owner, token)
            del self._subscriptions[key]
            self.world.events.subscriptions.pop(token, None)
            return {'unsubscribed': True, 'synthetic': True}
        if capability == 'character.health.refill':
            self.world.player['health'] = 100
            result = {'health': 100, 'maximum': 100}
        elif capability == 'character.invincibility.set':
            self._lease(owner, 'invincibility', self.world.player['invincible'])
            self.world.player['invincible'] = args['enabled']
            result = {'enabled': args['enabled']}
        elif capability == 'powers.equip.set':
            self._lease(owner, 'powers', self.world.player['powers_equipped'])
            self.world.player['powers_equipped'] = args['enabled']
            result = {'enabled': args['enabled']}
        elif capability == 'vehicle.repair':
            if not self.vehicle['present'] or not self.vehicle['driver']:
                raise SimulationError('UNAVAILABLE', 'No driven simulator vehicle is available')
            self.vehicle['health'] = 100
            result = {'health': 100, 'repaired': True}
        elif capability == 'world.time.set':
            self._lease(owner, 'time', self.world.time_hour)
            self.world.time_hour = args['hour'] + args['minute'] / 60
            result = {'hour': args['hour'], 'minute': args['minute']}
        else:
            raise SimulationError('UNAVAILABLE', 'Simulator does not implement this capability')
        self._applied += 1
        result['synthetic'] = True
        return result

    def _lease(self, owner, name, original):
        lease = self._leases.get(name)
        if lease is not None and lease['owner'] != owner:
            raise SimulationError('CONFLICT', 'This simulator override is owned by another client')
        if lease is None:
            self._leases[name] = {'owner': owner, 'original': original}

    def status(self, request_id, client_id, token):
        request = {'id': request_id, 'client_id': client_id}
        try:
            client = self._client(client_id, token)
            entry = self._requests.get((client['owner'], request_id))
            if entry is None:
                return self._error(request, 'UNKNOWN_REQUEST', 'No request with this ID belongs to this client')
            return deepcopy(entry['receipt'])
        except ValueError as error:
            code, message = self._error_fields(error)
            return self._error(request, code, message)

    def _release_job(self, key):
        entry = self._jobs.pop(key, None)
        if entry is not None and self._busy.get(entry['domain']) == key:
            del self._busy[entry['domain']]

    def cancel(self, request_id, client_id, token):
        current = self.status(request_id, client_id, token)
        if current['state'] in TERMINAL or current['state'] == 'indeterminate':
            return current
        client = self._client(client_id, token)
        key = (client['owner'], request_id)
        entry = self._requests[key]
        if entry.get('applied'):
            entry['receipt'] = self._error(entry['request'], 'INDETERMINATE',
                                            'Applied operation cannot be blindly cancelled', 'indeterminate', 'uncertain')
        else:
            entry['receipt'] = self._receipt(entry['request'], 'cancelled', cleanup='complete')
            self._release_job(key)
        return deepcopy(entry['receipt'])

    def advance(self, seconds=1 / 60, *, ticks=None):
        if ticks is not None:
            if type(ticks) is not int or not 0 <= ticks <= 216000:
                raise ValueError('ticks must be 0..216000')
            seconds = ticks / 60
        if type(seconds) not in (int, float) or not math.isfinite(seconds) or not 0 <= seconds <= 3600:
            raise ValueError('seconds must be finite and 0..3600')
        self.now += seconds
        for key, entry in list(self._jobs.items()):
            if entry['receipt']['state'] == 'indeterminate':
                continue
            request = entry['request']
            try:
                client = self._clients[request['client_id']]
                validate_request(request, self.describe(), client['permissions'])
                if (entry['domain'] == 'player' and entry['actor_generation'] != self.world.actor_generation):
                    raise SimulationError('STALE_REFERENCE', 'Actor changed before the operation was applied')
                entry['receipt']['state'] = 'pending'
                fault = entry['fault']
                if self.now + 1e-12 < entry['due'] or fault['state'] == 'pending':
                    continue
                result = None
                if fault['apply']:
                    result = self._apply(request['capability'], request['arguments'], entry['owner'])
                    entry['applied'] = True
                if fault['state'] == 'indeterminate':
                    entry['receipt'] = self._receipt(request, 'indeterminate', result=result,
                                                      error={'code': 'INDETERMINATE', 'message': 'Synthetic lost completion; reconcile the original request'},
                                                      cleanup='uncertain')
                elif fault['state'] == 'failed':
                    entry['receipt'] = self._error(request, 'SIMULATED_FAILURE', 'Configured simulator failure', 'failed', 'complete')
                    self._release_job(key)
                else:
                    entry['receipt'] = self._receipt(request, 'completed', result=result, verified=True, cleanup='complete')
                    self._release_job(key)
            except (ValueError, TypeError, KeyError) as error:
                code, message = self._error_fields(error)
                entry['receipt'] = self._error(request, code, message, 'failed', 'complete')
                self._release_job(key)
        return self.now

    def configure_next(self, capability, *, state='completed', delay=2 / 60, apply=None):
        """Test fixture only: configure one future async outcome without a new API capability."""
        if capability not in ASYNC or state not in ('completed', 'failed', 'pending', 'indeterminate'):
            raise ValueError('Unsupported synthetic fault configuration')
        if type(delay) not in (int, float) or not math.isfinite(delay) or not 0 <= delay <= 3600:
            raise ValueError('Synthetic delay is invalid')
        self._faults[capability] = {'state': state, 'delay': delay,
                                   'apply': state in ('completed', 'indeterminate') if apply is None else bool(apply)}

    def reconcile(self, request_id, client_id, token, *, outcome='completed'):
        """Fixture observation of an already-applied result; never repeats the effect."""
        if outcome not in ('completed', 'failed'):
            raise ValueError('Reconciliation outcome must be completed or failed')
        client = self._client(client_id, token)
        key = (client['owner'], request_id)
        entry = self._requests.get(key)
        if entry is None or entry['receipt']['state'] != 'indeterminate':
            raise SimulationError('CONFLICT', 'Only the original indeterminate request can be reconciled')
        entry['receipt'] = self._receipt(entry['request'], outcome, result=entry['receipt']['result'],
                                          verified=outcome == 'completed', cleanup='complete')
        self._release_job(key)
        return deepcopy(entry['receipt'])

    def close_client(self, client_id, token):
        client = self._client(client_id, token)
        owner = client['owner']
        uncertain = any(entry['owner'] == owner and entry['receipt']['state'] == 'indeterminate' for entry in self._jobs.values())
        for key, entry in list(self._jobs.items()):
            if entry['owner'] == owner:
                if entry['receipt']['state'] != 'indeterminate':
                    entry['receipt'] = self._receipt(entry['request'], 'cancelled', cleanup='complete')
                self._release_job(key)
        cleanup = self.world.release_owner(owner)
        for name, lease in list(self._leases.items()):
            if lease['owner'] != owner:
                continue
            if name == 'time':
                self.world.time_hour = lease['original']
            elif name == 'invincibility':
                self.world.player['invincible'] = lease['original']
            elif name == 'powers':
                self.world.player['powers_equipped'] = lease['original']
            del self._leases[name]
        for key in list(self._subscriptions):
            if key[0] == owner:
                del self._subscriptions[key]
        for key in list(self._requests):
            if key[0] == owner:
                del self._requests[key]
        del self._clients[client_id]
        self.world.events.emit('client.closed', {'client_id': client_id})
        return {'client_id': client_id, 'closed': True, 'cleanup': 'uncertain' if uncertain else 'complete',
                'released': cleanup, 'synthetic': True}

    def change_actor(self, model='sim.actor.person'):
        if model not in ('sim.actor.person', 'sim.actor.fox'):
            raise SimulationError('UNAVAILABLE', 'Unknown synthetic actor model')
        for name, field in (('invincibility', 'invincible'), ('powers', 'powers_equipped')):
            lease = self._leases.pop(name, None)
            if lease is not None:
                self.world.player[field] = lease['original']
        for key, entry in list(self._jobs.items()):
            if entry['domain'] == 'player' and entry['receipt']['state'] != 'indeterminate':
                entry['receipt'] = self._error(entry['request'], 'STALE_REFERENCE',
                                                'Actor changed before the operation was applied', 'failed', 'complete')
                self._release_job(key)
        self.world.actor_generation += 1
        self.world.player['model'] = model
        self.world.events.emit('actor.changed', {'actor': self.world.player_ref(), 'model': model})
        return self.world.player_ref()

    def set_ready(self, ready):
        """Fixture readiness transition; no ready event is invented while loading."""
        if type(ready) is not bool:
            raise ValueError('Readiness must be a boolean')
        changed = self.ready != ready
        self.ready = ready
        if changed and ready:
            self.world.events.emit('session.ready', {'session': self.session_id, 'synthetic': True})
        return self.describe()

    def reset_session(self):
        for client_id, client in list(self._clients.items()):
            self.close_client(client_id, client['token'])
        self.generation += 1
        self._requests.clear(); self._jobs.clear(); self._busy.clear(); self._leases.clear()
        self._subscriptions.clear(); self._faults.clear()
        self._new_world()
        return self.describe()

    def snapshot(self):
        return {'session': self.describe(), 'player': deepcopy(self.world.player),
                'actor': self.world.player_ref(), 'vehicle': deepcopy(self.vehicle),
                'time_hour': self.world.time_hour, 'weather': self.world.weather,
                'entities': [dict(deepcopy(value), reference=self.world.reference(key))
                             for key, value in sorted(self.world.entities.items())],
                'panels': deepcopy(list(self.world.panels.values())), 'synthetic': True}

    def export_scene(self, scene_id, client_id, token):
        """Game-free fixture export, retaining logical IDs rather than references."""
        client = self._client(client_id, token)
        scene = self.world.export_scene(client['owner'], scene_id)
        return {'schemaVersion': 1, 'id': scene['id'], 'objects': [
            {'id': item['id'], 'model': item['catalog_id'],
             'position': dict(zip(('x', 'y', 'z'), item['position'])),
             'rotation': dict(zip(('x', 'y', 'z'), item['rotation']))}
            for item in scene['entities']]}

    def metrics(self):
        return {'clients': len(self._clients), 'requests': len(self._requests),
                'pending_jobs': len(self._jobs), 'entities': len(self.world.entities),
                'panels': len(self.world.panels), 'scenes': len(self.world.scenes),
                'subscriptions': len(self._subscriptions), 'events': len(self.world.events.events),
                'event_limit': self.world.events.limit, 'leases': len(self._leases),
                'busy_domains': len(self._busy), 'applied_effects': self._applied,
                'simulated_seconds': self.now, 'synthetic': True}

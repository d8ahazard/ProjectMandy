"""Original SDK adapter. All gameplay stays in the shared trainer action model.

Only an explicit immutable owned session is accepted. This module neither
discovers processes nor reads process memory, scans a game, launches a title,
or exposes the underlying menu/native console to SDK packages.
"""
from __future__ import annotations

import copy
import ctypes
import hashlib
import importlib
import inspect
import json
import os
from pathlib import Path
import re
import secrets
import sys
import threading
import time

from projectmandy_sdk import API_VERSION, REGISTRY, SDKError, validate_request

ROOT = Path(__file__).resolve().parents[2]
_READ_LIMIT = 8 << 20
_SCOPES = frozenset(('ui.menu', 'character.read', 'character.modify'))


def _tools():
    path = str(ROOT / 'tools')
    if path not in sys.path:
        sys.path.insert(0, path)
    return importlib.import_module('pm_runtime')


def _menu():
    _tools()
    module = importlib.import_module('menu')
    if not callable(getattr(module, 'call', None)) or not callable(getattr(module, 'poll', None)):
        raise SDKError('HOST_UNAVAILABLE', 'This installation lacks the callable owned menu transport.')
    return module


def _object(path, limit=_READ_LIMIT):
    path = Path(path)
    if path.is_symlink() or not path.is_file() or path.stat().st_size > limit:
        raise SDKError('HOST_UNAVAILABLE', 'The owned session metadata is unavailable or too large.')
    raw = path.read_bytes()
    if len(raw) > limit:
        raise SDKError('HOST_UNAVAILABLE', 'The owned session metadata exceeds its limit.')
    result = json.loads(raw.decode('utf-8-sig'))
    if not isinstance(result, dict):
        raise SDKError('HOST_UNAVAILABLE', 'The owned session metadata is not an object.')
    return result


def _uptime_ms():
    if os.name == 'nt':
        kernel = ctypes.WinDLL('kernel32', use_last_error=True)
        kernel.GetTickCount64.restype = ctypes.c_uint64
        return int(kernel.GetTickCount64())
    return int(time.monotonic() * 1000)


def _uint(value):
    if type(value) is int and 0 <= value < 1 << 64:
        return value
    if isinstance(value, str) and value.isascii() and value.isdecimal() and 0 < len(value) <= 20:
        number = int(value)
        if number < 1 << 64:
            return number
    raise SDKError('BAD_OBSERVATION', 'The trainer returned an invalid observation counter.')


class PinnedSession:
    def __init__(self, state_path, *, identity_reader=None):
        supplied = Path(state_path).absolute()
        if supplied.is_symlink():
            raise SDKError('BAD_SESSION', 'Choose an ordinary owned session file.')
        self.path = supplied.resolve(strict=True)
        self.raw = self.path.read_bytes()
        if len(self.raw) > 1 << 20:
            raise SDKError('BAD_SESSION', 'Session receipt exceeds its 1 MiB bound.')
        self.state = json.loads(self.raw.decode('utf-8-sig'))
        if not isinstance(self.state, dict):
            raise SDKError('BAD_SESSION', 'Session receipt must be an object.')
        self.pid = self.state.get('pid')
        self.identity = self.state.get('identity')
        engine = self.state.get('engine') or {}
        self.binary = Path(self.state.get('binary') or engine.get('path') or '').resolve()
        self.expected_hash = self.state.get('binary_sha256') or engine.get('sha256') or ''
        if (type(self.pid) is not int or self.pid <= 0 or not isinstance(self.identity, dict) or
                type(self.identity.get('created')) is not int or self.identity['created'] <= 0 or
                not isinstance(self.expected_hash, str) or not re.fullmatch(r'[0-9a-fA-F]{64}', self.expected_hash)):
            raise SDKError('BAD_SESSION', 'Session requires exact process creation and executable identity.')
        if Path(self.identity.get('image', '')).resolve() != self.binary or not self.binary.is_file():
            raise SDKError('BAD_SESSION', 'Session executable identity does not agree.')
        before = self.binary.stat()
        if hashlib.sha256(self.binary.read_bytes()).hexdigest().lower() != self.expected_hash.lower():
            raise SDKError('BAD_SESSION', 'Session executable checksum differs from its receipt.')
        after = self.binary.stat()
        self.stamp = (after.st_size, after.st_mtime_ns)
        if (before.st_size, before.st_mtime_ns) != self.stamp:
            raise SDKError('BAD_SESSION', 'Executable changed during validation.')
        environment = self.state.get('native_environment') or self.state.get('explicit_env') or {}
        home = environment.get('SHVI_HOME')
        if not isinstance(home, str) or not Path(home).is_absolute():
            raise SDKError('BAD_SESSION', 'An explicit owned trainer home is required.')
        self.home = Path(home).resolve()
        if not self.home.is_dir() or self.home == ROOT or ROOT in self.home.parents:
            raise SDKError('BAD_SESSION', 'Trainer data must be outside source and exist locally.')
        if self.state.get('native_environment'):
            run = self.state.get('run')
            if not isinstance(run, str) or self.home != Path(run).resolve() / 'shvi':
                raise SDKError('BAD_SESSION', 'Trainer home does not belong to the explicit owned run.')
        else:
            addon = self.state.get('addon') or {}
            if addon.get('enabled') is not True or Path(addon.get('home', '')).resolve() != self.home:
                raise SDKError('BAD_SESSION', 'Launch receipt does not declare this trainer home.')
        self.identity_reader = identity_reader or _tools().identity
        self.public_id = 'live.' + hashlib.sha256(self.raw).hexdigest()[:32]
        self.verify()

    def verify(self):
        if self.path.read_bytes() != self.raw:
            raise SDKError('SESSION_CHANGED', 'The explicit session receipt changed; no retargeting is allowed.')
        stat = self.binary.stat()
        if (stat.st_size, stat.st_mtime_ns) != self.stamp:
            raise SDKError('SESSION_CHANGED', 'The qualified executable changed.')
        if self.identity_reader(self.pid) != self.identity:
            raise SDKError('SESSION_ENDED', 'The owned process ended or its identity changed.')


class LiveHost:
    """Small qualified vertical slice, with every other capability unavailable."""
    def __init__(self, state_path, *, allowed_permissions=('ui.menu', 'character.read'),
                 identity_reader=None, menu_api=None, uptime_ms=_uptime_ms,
                 max_requests=128, max_clients=32):
        self._pin = PinnedSession(state_path, identity_reader=identity_reader)
        self._menu = menu_api or _menu()
        self._uptime_ms = uptime_ms
        self._lock = threading.RLock()
        self._allowed = frozenset(allowed_permissions)
        if not self._allowed <= _SCOPES:
            raise SDKError('PERMISSION_DENIED', 'The live adapter supports only its documented permission scopes.')
        if type(max_requests) is not int or not 1 <= max_requests <= 1024 or type(max_clients) is not int or not 1 <= max_clients <= 64:
            raise SDKError('BAD_HOST', 'Host client and request budgets must be bounded.')
        self.max_requests, self.max_clients = max_requests, max_clients
        self._clients, self._jobs = {}, {}
        self._generation, self._actor = 1, None
        self._menu_owner = None
        self._cleanup = {}
        # The correlated action reply is published independently of ui_status.
        # Retain the newest observation, never a second source of authority.
        self._health_raw = None
        self._health_revision = -1
        self._health_blocked_revision = -1

    def _status_snapshot(self):
        try:
            return _object(self._pin.home / 'ui_status.json')
        except (OSError, ValueError, SDKError):
            return {}

    def _health(self, status):
        raw = status.get('sdk_health')
        if not isinstance(raw, dict):
            return None
        try:
            result = dict(available=raw.get('available') is True,
                          profile_qualified=raw.get('profile_qualified') is True,
                          maximum_available=raw.get('maximum_available') is True,
                          current=raw.get('current'), maximum=raw.get('maximum'),
                          actor_low=_uint(raw.get('actor_low', '0')),
                          actor_high=_uint(raw.get('actor_high', '0')),
                          revision=_uint(raw.get('revision', '0')),
                          observed_ms=_uint(raw.get('observed_ms', '0')),
                          actor_guard_version=raw.get('actor_guard_version', 0))
            if type(result['current']) is not int or not 0 <= result['current'] <= 1_000_000:
                return None
            if type(result['maximum']) is not int or not 0 <= result['maximum'] <= 1_000_000:
                return None
            age = self._uptime_ms() - result['observed_ms']
            result['fresh'] = 0 <= age <= 5000
            if result['available'] and not (result['actor_low'] or result['actor_high']):
                return None
            return result
        except (ValueError, SDKError, TypeError):
            return None

    def _remember_health(self, raw):
        """Monotonic publication merge; invalid newer evidence fails closed."""
        try:
            revision = _uint(raw.get('revision')) if isinstance(raw, dict) else self._health_revision
        except SDKError:
            revision = self._health_revision
        if revision < self._health_revision:
            return
        health = self._health({'sdk_health':raw})
        if health is None:
            self._health_revision = revision
            self._health_blocked_revision = max(self._health_blocked_revision, revision)
            self._health_raw = None
            return
        if revision <= self._health_blocked_revision:
            return
        if revision == self._health_revision and self._health_raw is not None:
            prior = self._health({'sdk_health':self._health_raw})
            # A revision identifies one immutable observation. Conflicting
            # actor/readiness/value fields cannot restore an older authority.
            if prior != health:
                self._health_blocked_revision = revision
                self._health_raw = None
            return
        self._health_revision = revision
        self._health_raw = copy.deepcopy(raw)

    def _current_health(self, status=None):
        try:
            self._pin.verify()
        except (OSError, SDKError):
            self._health_raw = None
            self._health_blocked_revision = max(self._health_blocked_revision, self._health_revision)
            return None
        snapshot = self._status_snapshot() if status is None else status
        if 'sdk_health' in snapshot:
            self._remember_health(snapshot['sdk_health'])
        # Freshness uses the current monotonic clock on every use. Merely
        # rereading or refreshing a session cannot renew an observation.
        return self._health({'sdk_health':self._health_raw})

    def _describe(self):
        try:
            self._pin.verify()
            valid = True
        except (OSError, SDKError):
            valid = False
        raw = self._status_snapshot() if valid else {}
        if not valid:
            self._health_raw = None
            self._health_blocked_revision = max(self._health_blocked_revision, self._health_revision)
        health = self._current_health(raw) if valid else None
        actor = (health['actor_low'], health['actor_high']) if health and health['available'] and health['fresh'] else None
        if self._actor is not None and actor != self._actor:
            self._generation += 1
        self._actor = actor
        qualified = bool(valid and health and health['profile_qualified'])
        ready = bool(qualified and health['available'] and health['fresh'])
        actor_id = ('actor.' + hashlib.sha256((self._pin.public_id + ':' + ':'.join(map(str, actor))).encode()).hexdigest()[:24]) if actor else None
        return dict(api_version=API_VERSION, session_id=self._pin.public_id, generation=self._generation,
                    context='local-story' if qualified else 'unknown', ready=ready,
                    adapter='projectmandy-owned-menu', build='sdk-host-v1', actor_id=actor_id,
                    qualification='qualified' if ready else 'unknown')

    def describe(self):
        with self._lock:
            return self._describe()

    def capabilities(self):
        with self._lock:
            current = self._describe()
            health = self._current_health()
            rows = []
            for id, spec in REGISTRY.items():
                available = id == 'session.describe'
                reason = 'This adapter does not implement this capability.'
                if id in ('trainer.menu.open', 'trainer.menu.close'):
                    try:self._pin.verify();available = True
                    except (OSError, SDKError):available = False
                    reason = '' if available else 'The explicit owned game session is no longer valid.'
                elif id == 'character.health.read':
                    available = bool(current['context'] == 'local-story' and health and health['profile_qualified'])
                    reason = '' if available else 'The trainer has not qualified its current health profile.'
                elif id == 'character.health.refill':
                    available = bool(current['ready'] and health and health['maximum_available'] and
                                     health['maximum'] > 0 and health['actor_guard_version'] == 1 and
                                     'expected_actor' in inspect.signature(self._menu.call).parameters)
                    reason = '' if available else 'Read fresh qualified health first; refill requires actor-pinned dispatch and a known maximum.'
                if id == 'session.describe':reason = ''
                rows.append(dict(id=id, available=available, reason=reason,
                                 evidence='experimental' if available else 'unsupported'))
            return rows

    def open_client(self, client_id, permissions):
        with self._lock:
            if (not isinstance(client_id, str) or not re.fullmatch(r'[A-Za-z0-9][A-Za-z0-9_.:-]{0,127}', client_id)
                    or not isinstance(permissions, (tuple, list)) or any(not isinstance(p, str) for p in permissions)):
                raise SDKError('BAD_CLIENT', 'Client identity and permission names must be explicit.')
            if client_id in self._clients or len(self._clients) >= self.max_clients:
                raise SDKError('CLIENT_LIMIT', 'Choose a unique client within the adapter budget.')
            if not set(permissions) <= self._allowed:
                raise SDKError('PERMISSION_DENIED', 'The operator did not allow these live permissions.')
            token = secrets.token_urlsafe(32)
            self._clients[client_id] = dict(token=token, permissions=tuple(permissions), closed=False)
            return dict(client_id=client_id, token=token)

    def _client(self, client_id, token):
        if not isinstance(client_id, str):
            raise SDKError('BAD_LEASE', 'This request does not own an active client lease.')
        row = self._clients.get(client_id)
        if row is None or row['closed'] or not isinstance(token, str) or not secrets.compare_digest(row['token'], token):
            raise SDKError('BAD_LEASE', 'This request does not own an active client lease.')
        return row

    def _receipt(self, request, state, *, result=None, code=None, message=None, verified=False, cleanup='not-required'):
        return {**{k: request[k] for k in ('api_version', 'id', 'client_id', 'session_id', 'generation', 'capability')},
                'state': state, 'result': result or {}, 'error': dict(code=code, message=message or code) if code else None,
                'verified': verified, 'cleanup': cleanup}

    def _observe(self, entry, reply):
        request = entry['request']
        if not isinstance(reply, dict) or reply.get('id') != entry['wire_id']:
            return self._receipt(request, 'indeterminate', code='REPLY_UNCERTAIN',
                                 message='Await the original correlated trainer reply; no action was resent.', cleanup='uncertain')
        if reply.get('pending'):
            return self._receipt(request, 'pending', cleanup='pending')
        if reply.get('ok') is not True:
            return self._receipt(request, 'refused', code='ACTION_REFUSED',
                                 message='The trainer refused this supported action.')
        result = reply.get('result') or {}
        capability = request['capability']
        if capability in ('trainer.menu.open', 'trainer.menu.close'):
            desired = capability.endswith('.open')
            if result.get('open') is not desired:
                return self._receipt(request, 'indeterminate', code='OBSERVATION_UNCERTAIN',
                                     message='Trainer acknowledgement did not contain the expected menu state.', cleanup='uncertain')
            if desired and entry['prior_open'] is False:
                self._menu_owner = request['client_id']
            if not desired and self._menu_owner == request['client_id']:
                self._menu_owner = None
            return self._receipt(request, 'completed', result={'open': desired}, verified=True)
        health = self._health(result)
        baseline = entry['before_health']
        if (not health or not health['available'] or not health['fresh'] or not health['profile_qualified'] or
                health['revision'] <= (baseline['revision'] if baseline else 0)):
            return self._receipt(request, 'indeterminate', code='OBSERVATION_UNCERTAIN',
                                 message='A fresh correlated health observation is required.', cleanup='uncertain')
        if capability == 'character.health.refill':
            if (not baseline or (health['actor_low'],health['actor_high']) != (baseline['actor_low'],baseline['actor_high']) or
                    not health['maximum_available'] or health['current'] != health['maximum']):
                return self._receipt(request, 'indeterminate', code='READBACK_UNCERTAIN',
                                     message='Refill did not produce the expected actor-bound health readback.', cleanup='uncertain')
        self._pin.verify()
        self._current_health()
        self._remember_health(result['sdk_health'])
        self._describe()
        # Return semantic values only; raw actor fields and transport paths stay private.
        return self._receipt(request, 'completed', result={'current': health['current'],
                             'maximum': health['maximum'] if health['maximum_available'] else None,
                             'observation_revision': health['revision']}, verified=True)

    def submit(self, request):
        with self._lock:
            validate_request(request)
            lease = self._client(request.get('client_id'), request.get('token'))
            key = (request['client_id'], request.get('id'))
            if key in self._jobs:
                previous = self._jobs[key]
                if previous['request'] != request:
                    raise SDKError('REQUEST_CONFLICT', 'An existing ID describes another action.')
                return copy.deepcopy(previous['receipt'])
            if len(self._jobs) >= self.max_requests:
                raise SDKError('HISTORY_FULL', 'The live adapter request history is full.')
            try:
                normalized = validate_request(request, self._describe(), lease['permissions'])
            except SDKError as error:
                return self._receipt(request, 'refused', code=error.code, message=error.message)
            capability = normalized['capability']
            status = next(r for r in self.capabilities() if r['id'] == capability)
            if not status['available']:
                return self._receipt(request, 'refused', code='CAPABILITY_UNAVAILABLE', message=status['reason'])
            if capability == 'session.describe':
                result = self._receipt(request, 'completed', result=self._describe(), verified=True)
                self._jobs[key] = dict(request=copy.deepcopy(request), receipt=result, wire_id=None)
                return copy.deepcopy(result)
            if self._menu_owner and self._menu_owner != request['client_id'] and capability.startswith('trainer.menu.'):
                return self._receipt(request, 'refused', code='RESOURCE_BUSY', message='Another SDK client owns this menu opening.')
            if any(job['receipt']['state'] in ('accepted','pending','indeterminate') for job in self._jobs.values()):
                return self._receipt(request, 'refused', code='TRANSPORT_BUSY', message='Reconcile the outstanding trainer request first.')
            self._pin.verify()
            before = self._status_snapshot()
            before_health = self._current_health(before)
            if capability == 'character.health.refill' and (not before_health or not before_health['fresh'] or
                    not before_health['available'] or not before_health['profile_qualified'] or
                    not before_health['maximum_available'] or before_health['maximum'] <= 0 or
                    before_health['actor_guard_version'] != 1):
                return self._receipt(request, 'refused', code='NOT_QUALIFIED',
                                     message='Read fresh actor-bound health before refilling.')
            wire_id = 'sdk_' + hashlib.sha256((request['client_id']+':'+request['id']).encode()).hexdigest()[:40]
            action, value = (('open','') if capability == 'trainer.menu.open' else ('close','') if capability == 'trainer.menu.close' else
                             ('activate','player.read') if capability == 'character.health.read' else ('activate','player.heal'))
            entry = dict(request=copy.deepcopy(request), wire_id=wire_id, action=action, value=value,
                         prior_open=before.get('open'), before_health=before_health)
            entry['receipt'] = self._receipt(request, 'accepted', cleanup='pending')
            self._jobs[key] = entry
            kwargs = dict(timeout=0, request_id=wire_id)
            if capability == 'character.health.refill':
                kwargs['expected_actor'] = dict(low=str(before_health['actor_low']), high=str(before_health['actor_high']),
                                                revision=str(before_health['revision']))
            try:
                reply = self._menu.call(self._pin.state, action, value, **kwargs)
                entry['receipt'] = self._observe(entry, reply)
            except ValueError as error:
                if str(error) == 'A previous UI request is still pending':
                    entry['receipt'] = self._receipt(request, 'refused', code='TRANSPORT_BUSY', message='Another trainer request is pending; this action was not submitted.')
                else:
                    entry['receipt'] = self._receipt(request, 'indeterminate', code='SUBMISSION_UNCERTAIN', message='Trainer submission is unconfirmed; query its original ID.', cleanup='uncertain')
            except Exception:
                entry['receipt'] = self._receipt(request, 'indeterminate', code='SUBMISSION_UNCERTAIN', message='Trainer submission is unconfirmed; query its original ID.', cleanup='uncertain')
            return copy.deepcopy(entry['receipt'])

    def _job(self, request_id, client_id, token):
        self._client(client_id, token)
        job = self._jobs.get((client_id, request_id))
        if job is None:
            raise SDKError('UNKNOWN_REQUEST', 'This client does not own the requested operation.')
        return job

    def status(self, request_id, client_id, token):
        with self._lock:
            entry = self._job(request_id, client_id, token)
            if entry['receipt']['state'] in ('accepted','pending','indeterminate'):
                try:
                    self._pin.verify()
                    reply = self._menu.poll(self._pin.state, entry['wire_id'], entry['action'], entry['value'], timeout=0)
                    entry['receipt'] = self._observe(entry, reply)
                except Exception:
                    pass
            return copy.deepcopy(entry['receipt'])

    def cancel(self, request_id, client_id, token):
        with self._lock:
            entry = self._job(request_id, client_id, token)
            # Consumed UI requests cannot safely be withdrawn. Reconcile first.
            return self.status(request_id, client_id, token)

    def close_client(self, client_id, token):
        with self._lock:
            self._client(client_id, token)
            owned = [j for (owner,_),j in self._jobs.items() if owner == client_id]
            for entry in owned:
                self.status(entry['request']['id'], client_id, token)
            if any(j['receipt']['state'] in ('accepted','pending','indeterminate') for j in owned):
                return dict(client_id=client_id, closed=False, cleanup='uncertain', message='An original trainer request still needs reconciliation.')
            if self._menu_owner == client_id:
                # An explicit, known-owned opening is the only menu we close.
                fresh = client_id not in self._cleanup
                cleanup_id = self._cleanup.setdefault(client_id, 'sdk_cleanup_' + secrets.token_hex(12))
                try:
                    self._pin.verify()
                    if fresh:
                        reply = self._menu.call(self._pin.state, 'close', '', request_id=cleanup_id, timeout=0)
                    else:
                        reply = self._menu.poll(self._pin.state, cleanup_id, 'close', '', timeout=0)
                except ValueError as error:
                    if fresh and str(error) == 'A previous UI request is still pending':
                        # This exact pre-publication refusal proves no cleanup was submitted.
                        self._cleanup.pop(client_id, None)
                    return dict(client_id=client_id, closed=False, cleanup='uncertain', message='Owned menu cleanup was not acknowledged.')
                except Exception:
                    return dict(client_id=client_id, closed=False, cleanup='uncertain', message='Owned menu cleanup was not acknowledged.')
                if (reply.get('id') != cleanup_id or reply.get('pending') or not reply.get('ok') or
                        (reply.get('result') or {}).get('open') is not False):
                    return dict(client_id=client_id, closed=False, cleanup='uncertain', message='Owned menu cleanup remains pending.')
                self._menu_owner = None
            self._clients[client_id]['closed'] = True
            return dict(client_id=client_id, closed=True, cleanup='complete')
